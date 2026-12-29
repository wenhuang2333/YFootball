<script setup lang="ts">
import { ref, computed, watch, onMounted } from "vue";
import { useRoute, useRouter } from "vue-router";
import { useAppStore } from "../app/store";
import CardPreview from "../components/CardPreview.vue";
import AssetPickerModal from "../components/AssetPickerModal.vue";
import PlayerDetailPreview from "../components/PlayerDetailPreview.vue";
import VersionDiff from "../components/VersionDiff.vue";
import {
  SAFE_PRESETS,
  EFFECT_OPTIONS,
  seriesBadgeClass,
  exportJSON,
} from "../app/series";
import { ElMessage } from "element-plus";
import { ArrowLeft, ImagePlus, Maximize2, Download } from "lucide-vue-next";

const route = useRoute();
const router = useRouter();
const store = useAppStore();

const itemId = computed(() => String(route.params.id || "new"));
const isNew = computed(() => itemId.value === "new");

const steps = [
  { key: "identity", label: "身份与发行" },
  { key: "pos", label: "位置与风格" },
  { key: "art", label: "卡面与外观" },
  { key: "raw", label: "基础能力" },
  { key: "growth", label: "成长配置" },
  { key: "skills", label: "技能与 AI" },
  { key: "check", label: "渠道与核对" },
];
const step = ref("identity");

const item = ref<any>({ Kind: "players", ID: "new", Edit: 0, Versions: [] });
const form = ref<any>(defaultForm());
const preview = ref<any>(null);
const conflict = ref<any>(null);
const readonly = ref(false);
const dirty = ref(false);
const reason = ref("");
const fieldFilter = ref("");
const pickerOpen = ref(false);
const detailOpen = ref(false);

function defaultForm() {
  const positions = store.dict.positions || ["CF", "SS", "LWF", "RWF", "AMF", "CMF", "LMF", "RMF", "DMF", "LB", "RB", "CB", "GK"];
  const fields = store.dict.fields || {};
  return {
    Name: "",
    Person: crypto.randomUUID(),
    English: "",
    Nation: "",
    Club: "",
    Season: "2026-27",
    Code: "",
    Intro: "",
    Seed: "",
    History: false,
    Academy: false,
    Series: "Moment",
    Asset: "",
    ArtMode: "FULL_ART",
    LayoutKey: "moment_full_art",
    Ink: "white",
    OvrSafe: { ...SAFE_PRESETS.doc29 },
    SeriesMeta: {
      art_mode: "FULL_ART",
      layout_key: "moment_full_art",
      ovr_safe: { ...SAFE_PRESETS.doc29 },
      show_pos: false,
      ink: "white",
      effect: "edge-glow",
    },
    Pos: "CF",
    Familiar: Object.fromEntries(positions.map((k: string) => [k, k === "CF" ? 3 : 0])),
    Foot: "R",
    Height: 180,
    Weight: 76,
    Age: 24,
    Weak: 3,
    Usage: 3,
    Health: 3,
    Stability: 3,
    Stars: 5,
    SourceOVR: 80,
    Raw: Object.fromEntries(Object.keys(fields).map((k) => [k, 60])),
    Innate: [] as string[],
    Learn: [] as string[],
    AI: [] as string[],
    Plan: "按位置推荐",
    Manual: Array(30).fill(0),
    Growth: Array(30).fill(10000),
    OverrideV: {} as Record<string, number>,
    OverrideD: {} as Record<string, number>,
    Cap: 35,
    Points: 6,
    Mul: 13000,
    D: Array(232).fill(60),
    V: Array(30).fill(60),
  };
}

function hydrateDefaults(target: any) {
  const d = defaultForm();
  for (const k of Object.keys(d)) {
    if (target[k] === undefined || target[k] === null) target[k] = (d as any)[k];
  }
  if (!target.SeriesMeta) {
    target.SeriesMeta = { ...store.effectiveSeriesMeta(target.Series) };
  }
  if (!target.OvrSafe) {
    target.OvrSafe = { ...(target.SeriesMeta.ovr_safe || SAFE_PRESETS.doc29) };
  }
  return target;
}

const latest = computed(() => item.value?.Versions?.at(-1));
const fixedIdentity = computed(() => !!item.value?.Versions?.length);

async function loadItem() {
  conflict.value = null;
  preview.value = null;
  reason.value = "";
  const copyId = route.query.copy ? String(route.query.copy) : "";
  if (isNew.value) {
    if (copyId && store.data.items?.[copyId]) {
      const src = await store.hydrate(store.data.items[copyId]);
      const base = JSON.parse(JSON.stringify(src.Draft || src.Versions.at(-1)));
      base.Code = "";
      item.value = { Kind: "players", ID: "new", Edit: 0, Versions: [] };
      form.value = hydrateDefaults(base);
    } else {
      item.value = { Kind: "players", ID: "new", Edit: 0, Versions: [] };
      form.value = defaultForm();
    }
    readonly.value = false;
    dirty.value = false;
    return;
  }
  const existing = store.data.items?.[itemId.value];
  if (!existing) {
    router.replace("/players");
    return;
  }
  const full = await store.hydrate(existing);
  item.value = full;
  form.value = hydrateDefaults(JSON.parse(JSON.stringify(full.Draft || full.Versions.at(-1))));
  readonly.value = !full.Draft;
  dirty.value = false;
}

onMounted(loadItem);
watch(() => route.fullPath, loadItem);

let suppressDirty = true;
watch(
  form,
  () => {
    if (suppressDirty) return;
    dirty.value = true;
    preview.value = null;
  },
  { deep: true },
);
watch(
  () => item.value,
  () => {
    suppressDirty = true;
    queueMicrotask(() => (suppressDirty = false));
  },
  { immediate: true },
);

const sameNamePeers = computed(() =>
  store.cards.filter(
    (c: any) =>
      c.Versions.at(-1).Name === form.value.Name &&
      c.Versions.at(-1).Person !== form.value.Person,
  ),
);

async function inheritFrom(id: string) {
  if (!id) return;
  const c = store.cards.find((x: any) => x.ID === id);
  if (!c) return;
  const full = await store.hydrate(c);
  const v = full?.Versions?.at(-1);
  if (!v) return;
  for (const k of [
    "Name", "Person", "English", "Nation", "Club", "Age", "History",
    "Height", "Weight", "Raw", "Familiar", "Foot", "Pos", "Weak",
    "Usage", "Health", "Stability", "Innate", "AI", "Learn",
  ]) {
    if (v[k] != null) form.value[k] = JSON.parse(JSON.stringify(v[k]));
  }
}

function setSeries(s: string) {
  form.value.Series = s;
  form.value.Academy = false;
  const def = store.effectiveSeriesMeta(s);
  form.value.SeriesMeta = { ...def };
  form.value.OvrSafe = { ...def.ovr_safe };
  form.value.LayoutKey = def.layout_key || "";
  form.value.Ink = def.ink || "white";
}

function toggleHistory() {
  form.value.Series = form.value.History ? "History" : "Moment";
  form.value.Academy = false;
  setSeries(form.value.Series);
}

function setMainPos(p: string) {
  form.value.Pos = p;
  form.value.Familiar[p] = 3;
}

function onPickAsset(asset: any) {
  if (asset.series && form.value.Series !== asset.series) {
    form.value.History = asset.category === "history";
    setSeries(asset.series);
  }
  form.value.Asset = asset.asset_id;
  if (asset.ovr_safe) {
    form.value.OvrSafe = { ...asset.ovr_safe };
    form.value.SeriesMeta.ovr_safe = { ...asset.ovr_safe };
  }
  if (asset.layout_key) {
    form.value.LayoutKey = asset.layout_key;
    form.value.SeriesMeta.layout_key = asset.layout_key;
  }
}

const rawEntries = computed(() =>
  Object.entries(store.dict.fields || {}).filter(([k, v]) =>
    `${k} ${v}`.toLowerCase().includes(fieldFilter.value.toLowerCase()),
  ),
);

const availableSkills = computed(() =>
  (store.dict.skills || []).filter(
    (s: string) => form.value.Pos === "GK" || !s.startsWith("守门员"),
  ),
);

const manualBudget = computed(() => Math.floor(((form.value.Cap - 1) * form.value.Points) / 2));
const manualUsed = computed(() => (form.value.Manual || []).reduce((a: number, b: number) => a + Number(b || 0), 0));

const stepState = (k: string) => {
  if (k === "identity") return form.value.Name && form.value.English && form.value.Code && form.value.Nation ? "ok" : "warn";
  if (k === "art") return form.value.Series === "普通" || form.value.Asset ? "ok" : "warn";
  return "";
};

async function saveDraft(): Promise<boolean> {
  if (store.busy) return false;
  store.busy = true;
  try {
    const res = await store.api(
      `players/${item.value.ID}/draft`,
      { Form: form.value },
      item.value.Edit,
    );
    item.value = { ...item.value, ...res, Draft: JSON.parse(JSON.stringify(form.value)) };
    dirty.value = false;
    await store.refresh();
    if (isNew.value) {
      router.replace(`/players/${res.ID}/edit`);
    }
    ElMessage.success("草稿已保存");
    return true;
  } catch (e: any) {
    if (e.status === 409 && !isNew.value) {
      await store.refresh();
      conflict.value = await store.hydrate(store.data.items[item.value.ID]);
    }
    ElMessage.error(e.message);
    return false;
  } finally {
    store.busy = false;
  }
}

async function runPreview() {
  if (dirty.value || item.value.ID === "new" || (!item.value.Draft && latest.value)) {
    const ok = await saveDraft();
    if (!ok) return;
  }
  store.busy = true;
  try {
    preview.value = await store.api(`players/${item.value.ID}/preview`, {}, item.value.Edit);
  } catch (e: any) {
    ElMessage.error(e.message);
  } finally {
    store.busy = false;
  }
}

async function publish() {
  if (!preview.value || !reason.value.trim()) return;
  store.busy = true;
  try {
    await store.api(
      `players/${item.value.ID}/publish`,
      { Digest: preview.value.digest, Reason: reason.value.trim() },
      item.value.Edit,
    );
    await store.refresh();
    ElMessage.success("已提交入库");
    router.push("/players");
  } catch (e: any) {
    ElMessage.error(e.message);
  } finally {
    store.busy = false;
  }
}

function loadVersion(v: any) {
  form.value = hydrateDefaults(JSON.parse(JSON.stringify(v)));
  dirty.value = true;
  preview.value = null;
}
</script>

<template>
  <div class="col" style="gap: 14px">
    <!-- Header -->
    <div class="row between">
      <div class="row">
        <button class="sm" @click="router.push('/players')"><ArrowLeft />球员库</button>
        <span class="pill" :class="seriesBadgeClass(form.Series)">{{ form.Series }}</span>
        <span class="pill navy mono">
          {{ item.ID === "new" ? "NEW" : `R${item.Edit} · V${item.Versions?.length || 0}` }}
        </span>
        <span v-if="item.Draft" class="pill pink">草稿</span>
        <span v-if="readonly" class="pill muted">只读</span>
      </div>
      <div class="row">
        <button class="sm violet" @click="detailOpen = true"><Maximize2 />详情预览</button>
        <button v-if="latest" class="sm" @click="exportJSON('edition.json', [latest])"><Download />导出</button>
        <button v-if="readonly && store.can('content.edit') && !item.Disabled" class="sm lime" @click="readonly = false">
          新建修订
        </button>
      </div>
    </div>

    <div class="workbench">
      <!-- Left steps -->
      <div class="panel wb-sticky wb-steps col" style="gap: 4px; padding: 10px">
        <button
          v-for="s in steps"
          :key="s.key"
          class="step-btn"
          :class="[step === s.key ? 'active' : '', stepState(s.key)]"
          @click="step = s.key"
        >
          <span>{{ s.label }}</span>
          <span class="dot" />
        </button>
      </div>

      <!-- Center form -->
      <fieldset :disabled="readonly || !store.can('content.edit')" style="border: 0; padding: 0; margin: 0; min-width: 0">
        <div class="panel col" style="gap: 14px">
          <!-- Step 1: Identity -->
          <template v-if="step === 'identity'">
            <div class="row between">
              <span class="kicker" style="color: var(--navy)">IDENTITY & EDITION</span>
              <select v-if="!fixedIdentity && store.cards.length" style="max-width: 260px" @change="inheritFrom(($event.target as HTMLSelectElement).value)">
                <option value="">继承已发行人物…</option>
                <option v-for="c in store.cards" :key="c.ID" :value="c.ID">
                  {{ c.Versions.at(-1).Name }} · {{ c.Versions.at(-1).Club || c.Versions.at(-1).Nation }}
                </option>
              </select>
            </div>

            <div v-if="sameNamePeers.length" class="row" style="gap: 6px">
              <span v-for="c in sameNamePeers" :key="c.ID" class="pill peach mono">
                重名: {{ c.Versions.at(-1).Person.slice(0, 8) }} / {{ c.Versions.at(-1).Nation }}
              </span>
            </div>

            <div class="field-grid">
              <label class="field">
                <span>名称 *</span>
                <input v-model.trim="form.Name" />
              </label>
              <label class="field">
                <span>英文名 *</span>
                <input v-model.trim="form.English" />
              </label>
              <label class="field">
                <span>人物 ID *</span>
                <input class="mono" v-model.trim="form.Person" :disabled="fixedIdentity" />
              </label>
              <label class="field">
                <span>发行标识 *</span>
                <input class="mono" v-model.trim="form.Code" :disabled="fixedIdentity" />
              </label>
              <label class="field">
                <span>历史人物</span>
                <label class="row" style="height: 36px; border: 2px solid var(--border); border-radius: 7px; padding: 0 10px">
                  <input type="checkbox" v-model="form.History" :disabled="fixedIdentity" style="width: auto; border: 0; padding: 0" @change="toggleHistory" />
                  <span class="mono">{{ form.History ? "HISTORY" : "ACTIVE" }}</span>
                </label>
              </label>
              <label class="field">
                <span>系列</span>
                <select :value="form.Series" :disabled="fixedIdentity" @change="setSeries(($event.target as HTMLSelectElement).value)">
                  <option
                    v-for="s in form.History ? ['Time', 'History', 'Glory', 'King'] : ['Moment', 'Critical', '普通']"
                    :key="s"
                    :value="s"
                  >
                    {{ s }}
                  </option>
                </select>
              </label>
              <label class="field">
                <span>国家 / 地区 *</span>
                <input v-model.trim="form.Nation" />
              </label>
              <label class="field">
                <span>俱乐部</span>
                <input v-model.trim="form.Club" />
              </label>
              <label class="field">
                <span>赛季 / 日期 *</span>
                <input v-model.trim="form.Season" />
              </label>
              <label class="field">
                <span>外观种子</span>
                <input class="mono" v-model.trim="form.Seed" />
              </label>
              <template v-if="form.Series === '普通'">
                <label class="field">
                  <span>星级 1–5</span>
                  <input class="mono" type="number" min="1" max="5" v-model.number="form.Stars" />
                </label>
                <label class="field">
                  <span>来源总评</span>
                  <input class="mono" type="number" min="1" max="99" v-model.number="form.SourceOVR" />
                </label>
              </template>
              <label class="field" style="grid-column: 1 / -1">
                <span>简介</span>
                <textarea v-model="form.Intro" />
              </label>
            </div>
          </template>

          <!-- Step 2: Position -->
          <template v-else-if="step === 'pos'">
            <span class="kicker" style="color: var(--navy)">POSITION & BIOMETRICS</span>
            <div class="field-grid">
              <label class="field">
                <span>惯用脚</span>
                <select v-model="form.Foot"><option value="R">R</option><option value="L">L</option></select>
              </label>
              <label class="field"><span>身高 155–215</span><input class="mono" type="number" v-model.number="form.Height" /></label>
              <label class="field"><span>体重 50–115</span><input class="mono" type="number" v-model.number="form.Weight" /></label>
              <label class="field"><span>年龄 15–45</span><input class="mono" type="number" v-model.number="form.Age" /></label>
              <label class="field"><span>逆足精度 1–5</span><input class="mono" type="number" min="1" max="5" v-model.number="form.Weak" /></label>
              <label class="field"><span>逆足使用 1–5</span><input class="mono" type="number" min="1" max="5" v-model.number="form.Usage" /></label>
              <label class="field"><span>抗伤 1–5</span><input class="mono" type="number" min="1" max="5" v-model.number="form.Health" /></label>
              <label class="field"><span>稳定性 1–5</span><input class="mono" type="number" min="1" max="5" v-model.number="form.Stability" /></label>
            </div>
            <div class="pos-grid">
              <div v-for="k in store.dict.positions" :key="k" class="pos-cell">
                <button class="sm" :class="{ lime: form.Pos === k }" @click="setMainPos(k)">{{ k }}</button>
                <select v-model.number="form.Familiar[k]" :disabled="k === form.Pos" style="width: 52px; padding: 3px 6px">
                  <option v-for="n in [0, 1, 2, 3]" :key="n" :value="n">{{ n }}</option>
                </select>
              </div>
            </div>
          </template>

          <!-- Step 3: Art & Safe Zone -->
          <template v-else-if="step === 'art'">
            <div class="row between">
              <span class="kicker" style="color: var(--navy)">FULL_ART & OVR_SAFE</span>
              <button class="lime" @click="pickerOpen = true"><ImagePlus />选择素材</button>
            </div>
            <div class="field-grid">
              <label class="field" style="grid-column: 1 / -1">
                <span>asset_id (64-hex)</span>
                <input class="mono" v-model="form.Asset" placeholder="从素材库选择或填入 64 位 ID" />
              </label>
              <label class="field">
                <span>art_mode</span>
                <select v-model="form.ArtMode" @change="form.SeriesMeta.art_mode = form.ArtMode">
                  <option value="FULL_ART">FULL_ART</option>
                  <option value="COMPOSITE">COMPOSITE</option>
                </select>
              </label>
              <label class="field">
                <span>layout_key</span>
                <input class="mono" v-model="form.LayoutKey" @input="form.SeriesMeta.layout_key = form.LayoutKey" />
              </label>
              <label class="field">
                <span>effect</span>
                <select v-model="form.SeriesMeta.effect">
                  <option v-for="ef in EFFECT_OPTIONS" :key="ef" :value="ef">{{ ef }}</option>
                </select>
              </label>
              <label class="field">
                <span>ink</span>
                <select v-model="form.Ink" @change="form.SeriesMeta.ink = form.Ink">
                  <option value="white">white</option>
                  <option value="black">black</option>
                </select>
              </label>
            </div>
            <div class="row">
              <button class="sm" @click="form.OvrSafe = { ...SAFE_PRESETS.league }; form.SeriesMeta.ovr_safe = { ...SAFE_PRESETS.league }">
                联赛安全区预设
              </button>
              <button class="sm" @click="form.OvrSafe = { ...SAFE_PRESETS.doc29 }; form.SeriesMeta.ovr_safe = { ...SAFE_PRESETS.doc29 }">
                文档29 预设
              </button>
              <label class="row" style="cursor: pointer; font-size: 12px; font-weight: 700">
                <input type="checkbox" v-model="form.SeriesMeta.show_pos" style="width: auto" />
                叠加 Pos
              </label>
            </div>
          </template>

          <!-- Step 4: Raw 82 + Override V/D -->
          <template v-else-if="step === 'raw'">
            <div class="row between">
              <span class="kicker" style="color: var(--navy)">RAW 82</span>
              <div class="row">
                <input v-model="fieldFilter" placeholder="检索字段" style="width: 180px" />
                <button class="sm" @click="rawEntries.forEach(([k]) => (form.Raw[k] = 60))">重置组=60</button>
              </div>
            </div>
            <div class="attrs-grid">
              <label v-for="[k, v] in rawEntries" :key="k" class="attr-item" :title="k">
                <span>{{ v }}</span>
                <input class="mono" type="number" min="1" max="99" v-model.number="form.Raw[k]" />
              </label>
            </div>
            <details v-for="k in ['V', 'D']" :key="k" style="margin-top: 8px">
              <summary class="mono" style="cursor: pointer; font-weight: 700; padding: 8px; background: #f0eff9; border-radius: 6px">
                {{ k }} 独立覆盖 ({{ Object.keys(form["Override" + k] || {}).length }} / {{ store.dict[k]?.length || 0 }})
              </summary>
              <div class="attrs-grid" style="margin-top: 8px; max-height: 280px; overflow: auto">
                <label v-for="(label, n) in store.dict[k]" :key="n" class="attr-item">
                  <span>{{ label }}</span>
                  <input
                    class="mono"
                    type="number"
                    min="1"
                    max="99"
                    :placeholder="String(preview?.candidate?.[k]?.[n]?.toFixed(0) ?? '自动')"
                    :value="form['Override' + k]?.[n]"
                    @change="
                      ($event.target as HTMLInputElement).value === ''
                        ? delete form['Override' + k][n]
                        : (form['Override' + k][n] = Number(($event.target as HTMLInputElement).value))
                    "
                  />
                </label>
              </div>
            </details>
          </template>

          <!-- Step 5: Growth -->
          <template v-else-if="step === 'growth'">
            <span class="kicker" style="color: var(--navy)">GROWTH CONFIG</span>
            <div class="field-grid">
              <label class="field"><span>base_cap 1–99</span><input class="mono" type="number" min="1" max="99" v-model.number="form.Cap" /></label>
              <label class="field"><span>points_x2 0–12</span><input class="mono" type="number" min="0" max="12" v-model.number="form.Points" /></label>
              <label class="field"><span>growth_mul_bp</span><input class="mono" type="number" min="0" max="20000" v-model.number="form.Mul" /></label>
              <label class="field">
                <span>试算方案</span>
                <select v-model="form.Plan">
                  <option>未分配</option>
                  <option>按位置推荐</option>
                  <option>手动</option>
                </select>
              </label>
            </div>
            <div v-if="form.Plan === '手动'" class="col">
              <span class="pill" :class="manualUsed <= manualBudget ? 'ok' : 'danger'">
                {{ manualUsed }} / {{ manualBudget }} 点
              </span>
              <div class="attrs-grid">
                <label v-for="(label, n) in store.dict.V" :key="n" class="attr-item">
                  <span>{{ label }}</span>
                  <input class="mono" type="number" min="0" v-model.number="form.Manual[n]" />
                </label>
              </div>
            </div>
            <details>
              <summary class="mono" style="cursor: pointer; font-weight: 700; padding: 8px; background: #f0eff9; border-radius: 6px">
                vis_growth_bp[30]
              </summary>
              <div class="attrs-grid" style="margin-top: 8px">
                <label v-for="(label, n) in store.dict.V" :key="n" class="attr-item">
                  <span>{{ label }}</span>
                  <input class="mono" type="number" min="0" max="20000" v-model.number="form.Growth[n]" />
                </label>
              </div>
            </details>
          </template>

          <!-- Step 6: Skills & AI -->
          <template v-else-if="step === 'skills'">
            <div
              v-for="(label, k) in { Innate: '天生技能', Learn: '后天白名单 (≤3槽)', AI: 'AI 特性' }"
              :key="k"
              class="col"
            >
              <div class="row between">
                <span class="kicker" style="color: var(--navy)">{{ label }}</span>
                <span class="pill muted mono">{{ form[k]?.length || 0 }}</span>
              </div>
              <div class="row" style="gap: 6px">
                <label
                  v-for="sk in k === 'AI' ? store.dict.traits : availableSkills"
                  :key="sk"
                  class="skill-chip"
                  :class="{ on: form[k]?.includes(sk) }"
                  :title="store.dict.effects?.[sk]"
                >
                  <input type="checkbox" :value="sk" v-model="form[k]" hidden />
                  {{ sk }}
                </label>
              </div>
            </div>
          </template>

          <!-- Step 7: Channel & Review -->
          <template v-else>
            <span class="kicker" style="color: var(--navy)">CHANNEL & VERSIONS</span>
            <label v-if="!form.History && form.Series !== '普通'" class="row" style="cursor: pointer; font-weight: 700">
              <input type="checkbox" v-model="form.Academy" style="width: auto" />
              允许青训极稀有产出
            </label>
            <span v-else class="pill muted mono">
              {{ form.History ? "HISTORY · 仅限时池" : "NORMAL · 普通卡池" }}
            </span>

            <div v-if="conflict" class="panel" style="background: #ffe4e8; border-color: var(--danger); box-shadow: none">
              <div class="row between">
                <b style="color: #9f1239">版本冲突</b>
                <button class="sm" @click="loadItem">放弃本地并载入最新</button>
              </div>
            </div>

            <VersionDiff
              v-if="preview"
              :before="latest"
              :after="preview.candidate"
              :references="preview.references"
            />

            <div v-if="item.Versions?.length" class="row" style="gap: 6px">
              <button v-for="(v, n) in item.Versions" :key="n" class="sm" @click="loadVersion(v)">
                回填 V{{ Number(n) + 1 }}
              </button>
            </div>
          </template>
        </div>
      </fieldset>

      <!-- Right sticky live CardPreview & growth -->
      <div class="wb-sticky col" style="gap: 12px">
        <div class="panel dark col" style="align-items: center; gap: 12px">
          <CardPreview
            :asset-id="form.Asset"
            :series="form.Series"
            :ovr="preview?.candidate?.OVR ?? latest?.OVR ?? '—'"
            :pos="form.Pos"
            :ink="form.Ink"
            :show-pos="!!form.SeriesMeta?.show_pos"
            :effect="form.SeriesMeta?.effect || 'none'"
            :ovr-safe="form.OvrSafe"
            :width="248"
            :editable="!readonly && store.can('content.edit')"
            :show-controls="true"
            :show-safe-box="true"
            @update:ovr-safe="form.OvrSafe = $event; form.SeriesMeta.ovr_safe = $event"
            @update:ink="form.Ink = $event; form.SeriesMeta.ink = $event"
            @update:show-pos="form.SeriesMeta.show_pos = $event"
            @update:effect="form.SeriesMeta.effect = $event"
          />
          <div v-if="preview" class="mono" style="font-size: 11px; color: var(--lime); text-align: center">
            {{ preview.summary }}
          </div>
        </div>

        <div v-if="preview?.levels?.length" class="panel col" style="gap: 6px">
          <span class="kicker" style="color: var(--navy)">3-TIER SIM</span>
          <div v-for="lv in preview.levels" :key="`${lv.等级}-${lv.突破}`" class="row between mono" style="font-size: 12px">
            <span>LV.{{ lv.等级 }} +{{ lv.突破 }}</span>
            <b style="font-size: 16px; color: var(--violet)">{{ lv.总评 }}</b>
            <span style="color: var(--muted)">€{{ lv.身价?.toLocaleString() }}</span>
          </div>
        </div>
      </div>
    </div>

    <!-- Bottom bar -->
    <div class="wb-footer">
      <div class="row">
        <span class="mono" style="font-size: 12px; color: var(--muted)">
          {{ dirty ? "● 未保存" : "✓ 已同步" }}
        </span>
      </div>
      <div class="row">
        <button v-if="store.can('content.edit') && !readonly" :disabled="store.busy" @click="saveDraft">
          保存草稿
        </button>
        <button v-if="!readonly" class="lime" :disabled="store.busy" @click="runPreview">
          {{ store.can("content.edit") ? "保存并试算" : "核对已保存草稿" }}
        </button>
        <template v-if="preview && store.publishRight('players') && !readonly">
          <input v-model="reason" placeholder="提交原因 *" style="width: 180px" />
          <button class="navy" :disabled="store.busy || !reason.trim()" @click="publish">确认发布</button>
        </template>
      </div>
    </div>

    <AssetPickerModal
      v-model="pickerOpen"
      purpose="card"
      :default-series="form.Series === '普通' ? '普通' : form.Series"
      @select="onPickAsset"
    />

    <PlayerDetailPreview
      v-model="detailOpen"
      :player="preview?.candidate || form"
      :levels="preview?.levels"
      :ovr="preview?.candidate?.OVR ?? latest?.OVR"
      :ovr-safe="form.OvrSafe"
      :effect="form.SeriesMeta?.effect"
      :show-pos="!!form.SeriesMeta?.show_pos"
    />
  </div>
</template>

<style scoped>
.pos-grid {
  display: grid;
  grid-template-columns: repeat(auto-fill, minmax(112px, 1fr));
  gap: 8px;
}
.pos-cell {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 4px;
  padding: 6px;
  border: 1.5px solid #d9d8cf;
  border-radius: 7px;
  background: #faf9f5;
}
.attrs-grid {
  display: grid;
  grid-template-columns: repeat(auto-fill, minmax(145px, 1fr));
  gap: 6px;
}
.attr-item {
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 6px;
  padding: 4px 8px;
  background: #faf9f5;
  border: 1px solid #d9d8cf;
  border-radius: 6px;
  font-size: 12px;
}
.attr-item input {
  width: 60px;
  padding: 3px 6px;
  text-align: right;
  font-size: 12px;
}
.skill-chip {
  padding: 5px 9px;
  border: 1.5px solid #cbd5e1;
  border-radius: 6px;
  font-size: 12px;
  cursor: pointer;
  background: #fff;
  font-weight: 600;
}
.skill-chip.on {
  background: var(--lime);
  border-color: var(--navy);
  font-weight: 800;
}
</style>
