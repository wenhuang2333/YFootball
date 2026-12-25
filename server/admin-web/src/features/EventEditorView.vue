<script setup lang="ts">
import { ref, computed, watch, onMounted } from "vue";
import { useRoute, useRouter } from "vue-router";
import { useAppStore } from "../app/store";
import { presets } from "../formations";
import ScheduleEditor from "../components/ScheduleEditor.vue";
import SquadBoard from "../components/SquadBoard.vue";
import RewardPack from "../components/RewardPack.vue";
import AssetPickerModal from "../components/AssetPickerModal.vue";
import VersionDiff from "../components/VersionDiff.vue";
import { itemStatus, statusPillClass } from "../app/series";
import { ElMessage } from "element-plus";
import { ArrowLeft, ImagePlus, Plus, Copy } from "lucide-vue-next";

const route = useRoute();
const router = useRouter();
const store = useAppStore();

const itemId = computed(() => String(route.params.id || "new"));
const isNew = computed(() => itemId.value === "new");
const step = ref<"meta" | "stages" | "squad" | "check">("meta");
const activeStage = ref(0);

const item = ref<any>({ Kind: "events", ID: "new", Edit: 0, Versions: [] });
const form = ref<any>(defaultForm());
const preview = ref<any>(null);
const readonly = ref(false);
const dirty = ref(false);
const reason = ref("");
const pickerOpen = ref(false);
const pickerTarget = ref<"cover" | "stage">("cover");
const simPhase = ref("首次进入");
const simPassed = ref<string[]>([]);

function defaultForm() {
  const t = store.now;
  return {
    Name: "",
    Intro: "",
    Rules: "",
    Asset: "",
    Sort: 0,
    Bonus: 0,
    AllPack: [],
    Notice: new Date(t),
    Start: new Date(t + 3600000),
    End: new Date(t + 7 * 86400000),
    Stages: [] as any[],
  };
}

function hydrateEvent(f: any) {
  f.Stages ??= [];
  f.AllPack ??= [];
  for (const s of f.Stages) {
    s.ID ||= crypto.randomUUID();
    s.Squad ??= [];
    s.Tactics ??= [50, 50, 50, 50];
    s.FirstPack ??= [];
    s.RepeatPack ??= [];
    s.Requires ??= [];
    for (const x of s.Squad) {
      x.Trained ??= [];
      x.Fame ??= 0;
      x.OverrideV ??= {};
      x.OverrideD ??= {};
    }
  }
  return f;
}

const latest = computed(() => item.value?.Versions?.at(-1));
const currentStage = computed(() => form.value.Stages[activeStage.value]);

async function loadItem() {
  preview.value = null;
  reason.value = "";
  const copyId = route.query.copy ? String(route.query.copy) : "";
  if (isNew.value) {
    if (copyId && store.data.items?.[copyId]) {
      const src = await store.hydrate(store.data.items[copyId]);
      const base = hydrateEvent(JSON.parse(JSON.stringify(src.Draft || src.Versions.at(-1))));
      item.value = { Kind: "events", ID: "new", Edit: 0, Versions: [] };
      form.value = base;
    } else {
      item.value = { Kind: "events", ID: "new", Edit: 0, Versions: [] };
      form.value = defaultForm();
    }
    readonly.value = false;
    dirty.value = false;
    return;
  }
  const existing = store.data.items?.[itemId.value];
  if (!existing) {
    router.replace("/events");
    return;
  }
  const full = await store.hydrate(existing);
  const f = hydrateEvent(JSON.parse(JSON.stringify(full.Draft || full.Versions.at(-1))));
  // Hydrate referenced squad cards so SquadBoard can display names/stats
  const ids = new Set<string>();
  for (const st of f.Stages) for (const sl of st.Squad) ids.add(sl.ID);
  await Promise.all(Array.from(ids, (k) => store.data.items[k] && store.hydrate(store.data.items[k])));
  if (f.Asset) store.loadImage(f.Asset, 640);
  item.value = full;
  form.value = f;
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

function addStage(clone?: any) {
  const list = form.value.Stages;
  const st = clone
    ? JSON.parse(JSON.stringify(clone))
    : {
        Name: `关卡 ${list.length + 1}`,
        Description: "",
        Team: "",
        Kit: "",
        Asset: "",
        Badge: "",
        Condition: "获胜",
        First: 3000,
        Repeat: 0,
        Limit: 0,
        Attempts: 0,
        Goals: 0,
        Margin: 0,
        Against: null,
        Minutes: 8,
        Difficulty: 3,
        Stadium: 1,
        Weather: "晴",
        TimeOfDay: "日间",
        Home: true,
        Extra: false,
        Daily: false,
        Squad: [],
        FirstPack: [],
        RepeatPack: [],
        Tactics: [50, 50, 50, 50],
        Captain: 0,
        Kicker: 0,
        Requires: list.length ? [list.at(-1).ID] : [],
      };
  st.ID = crypto.randomUUID();
  list.push(st);
  activeStage.value = list.length - 1;
  step.value = "stages";
}

function removeStage(idx: number) {
  const removed = form.value.Stages.splice(idx, 1)[0];
  for (const s of form.value.Stages) {
    s.Requires = (s.Requires || []).filter((k: string) => k !== removed.ID);
  }
  activeStage.value = Math.max(0, Math.min(activeStage.value, form.value.Stages.length - 1));
}

async function addSquadCard(e: Event) {
  const el = e.target as HTMLSelectElement;
  const id = el.value;
  el.value = "";
  if (!id || !currentStage.value) return;
  const c = store.cards.find((x: any) => x.ID === id);
  if (!c) return;
  await store.hydrate(c);
  const v = c.Versions.at(-1);
  const [Pos, X, Y] = presets["4-3-3"][currentStage.value.Squad.length] || [v.Pos, 0, 0];
  currentStage.value.Squad.push({
    ID: c.ID,
    Rev: c.Versions.length,
    Pos,
    X,
    Y,
    Stars: v.Stars,
    Level: 1,
    BT: 0,
    Fame: 0,
    Energy: 100,
    Arrow: 3,
    Trained: [],
    Instruction: "",
    Plan: "未分配",
    Manual: Array(26).fill(0),
    OverrideV: {},
    OverrideD: {},
    Skills: [...(v.Innate || [])],
    Traits: [...(v.AI || [])],
  });
}

function simStageState(s: any) {
  if (["未开放", "已过期"].includes(simPhase.value)) return simPhase.value;
  if (simPhase.value === "已全通" || (simPhase.value === "部分通关" && simPassed.value.includes(s.ID))) {
    return "首通已领";
  }
  return (s.Requires || []).every((k: string) => simPhase.value === "部分通关" && simPassed.value.includes(k))
    ? "可挑战"
    : "锁关";
}

function onPickAsset(asset: any) {
  if (pickerTarget.value === "cover") {
    form.value.Asset = asset.asset_id;
  } else if (currentStage.value) {
    currentStage.value.Asset = asset.asset_id;
  }
  store.loadImage(asset.asset_id, 640);
}

const firstTotalEUR = computed(
  () => Number(form.value.Bonus || 0) + form.value.Stages.reduce((a: number, s: any) => a + Number(s.First || 0), 0),
);

async function saveDraft(): Promise<boolean> {
  store.busy = true;
  try {
    const res = await store.api(`events/${item.value.ID}/draft`, { Form: form.value }, item.value.Edit);
    item.value = { ...item.value, ...res, Draft: JSON.parse(JSON.stringify(form.value)) };
    dirty.value = false;
    await store.refresh();
    if (isNew.value) router.replace(`/events/${res.ID}/edit`);
    ElMessage.success("草稿已保存");
    return true;
  } catch (e: any) {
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
    preview.value = await store.api(`events/${item.value.ID}/preview`, {}, item.value.Edit);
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
      `events/${item.value.ID}/publish`,
      { Digest: preview.value.digest, Reason: reason.value.trim() },
      item.value.Edit,
    );
    await store.refresh();
    ElMessage.success("活动已发布");
    router.push("/events");
  } catch (e: any) {
    ElMessage.error(e.message);
  } finally {
    store.busy = false;
  }
}
</script>

<template>
  <div class="col" style="gap: 14px">
    <div class="row between">
      <div class="row">
        <button class="sm" @click="router.push('/events')"><ArrowLeft />活动列表</button>
        <span class="pill" :class="statusPillClass(itemStatus(item, store.now))">
          {{ itemStatus(item, store.now) }} · V{{ item.Versions?.length || 0 }}
        </span>
        <span v-if="item.Draft" class="pill pink">草稿</span>
        <span v-if="readonly" class="pill muted">只读</span>
      </div>
      <div class="row">
        <button v-if="readonly && store.can('content.edit')" class="sm lime" @click="readonly = false">
          新建修订
        </button>
      </div>
    </div>

    <div class="workbench">
      <!-- Left steps + stages list -->
      <div class="panel wb-sticky wb-steps col" style="gap: 4px; padding: 10px">
        <button class="step-btn" :class="{ active: step === 'meta' }" @click="step = 'meta'"><span>活动资料</span><span class="dot" /></button>
        <button class="step-btn" :class="{ active: step === 'stages' }" @click="step = 'stages'"><span>关卡规则</span><span class="dot" /></button>
        <button class="step-btn" :class="{ active: step === 'squad' }" @click="step = 'squad'"><span>对手阵型</span><span class="dot" /></button>
        <button class="step-btn" :class="{ active: step === 'check' }" @click="step = 'check'"><span>发布核对</span><span class="dot" /></button>

        <div style="border-top: 1.5px solid #dcdbd1; margin: 8px 0 4px; padding-top: 8px" class="col">
          <div class="row between">
            <span class="kicker">STAGES · {{ form.Stages.length }}</span>
            <button v-if="!readonly" class="sm lime" style="padding: 2px 6px" @click="addStage()"><Plus style="width: 12px; height: 12px" /></button>
          </div>
          <button
            v-for="(s, n) in form.Stages"
            :key="s.ID"
            class="step-btn mono"
            :class="{ active: activeStage === n && (step === 'stages' || step === 'squad') }"
            style="font-size: 11px"
            @click="activeStage = Number(n); if (step === 'meta') step = 'stages'"
          >
            <span style="overflow: hidden; text-overflow: ellipsis">{{ Number(n) + 1 }}. {{ s.Name || "未命名" }}</span>
            <span class="pill muted" style="font-size: 9px">{{ s.Squad?.length || 0 }}</span>
          </button>
        </div>
      </div>

      <!-- Center -->
      <fieldset :disabled="readonly || !store.can('content.edit')" style="border: 0; padding: 0; margin: 0; min-width: 0">
        <div class="col" style="gap: 14px">
          <div v-if="step === 'meta'" class="panel col" style="gap: 12px">
            <div class="row between">
              <span class="kicker" style="color: var(--navy)">EVENT META</span>
              <button class="sm lime" @click="pickerTarget = 'cover'; pickerOpen = true"><ImagePlus />封面 16:9</button>
            </div>
            <img v-if="store.getImage(form.Asset, 640)" :src="store.getImage(form.Asset, 640)" style="width: 100%; max-height: 220px; object-fit: cover; border-radius: 8px; border: 2px solid var(--violet)" />
            <div class="field-grid">
              <label class="field" style="grid-column: 1 / -1"><span>标题 *</span><input v-model="form.Name" /></label>
              <label class="field"><span>排序值</span><input class="mono" type="number" v-model.number="form.Sort" /></label>
              <label class="field"><span>首次全通 €</span><input class="mono" type="number" min="0" v-model.number="form.Bonus" /></label>
              <label class="field" style="grid-column: 1 / -1"><span>短介绍</span><input v-model="form.Intro" /></label>
              <label class="field" style="grid-column: 1 / -1"><span>长规则</span><textarea v-model="form.Rules" /></label>
            </div>
            <ScheduleEditor
              inline
              :item-id="item.ID"
              :notice="form.Notice"
              :start="form.Start"
              :end="form.End"
              :disabled="readonly"
              @update:notice="form.Notice = $event"
              @update:start="form.Start = $event"
              @update:end="form.End = $event"
            />
            <RewardPack title="全通奖励包" :pack="form.AllPack" :disabled="readonly" />
          </div>

          <div v-else-if="step === 'stages'" class="panel col" style="gap: 14px">
            <template v-if="currentStage">
              <div class="row between">
                <span class="kicker" style="color: var(--navy)">STAGE {{ activeStage + 1 }}</span>
                <div class="row">
                  <button class="sm" @click="pickerTarget = 'stage'; pickerOpen = true"><ImagePlus />独立封面</button>
                  <button class="sm" @click="addStage(currentStage)"><Copy />复制</button>
                  <button class="sm danger" @click="removeStage(activeStage)">移除</button>
                </div>
              </div>
              <div class="field-grid">
                <label class="field"><span>关卡名 *</span><input v-model="currentStage.Name" /></label>
                <label class="field"><span>对手队名 *</span><input v-model="currentStage.Team" /></label>
                <label class="field"><span>球衣</span><input v-model="currentStage.Kit" /></label>
                <label class="field"><span>说明</span><input v-model="currentStage.Description" /></label>
                <label class="field">
                  <span>比赛分钟</span>
                  <select v-model.number="currentStage.Minutes"><option v-for="m in [6, 8, 10, 12, 15]" :key="m" :value="m">{{ m }}</option></select>
                </label>
                <label class="field">
                  <span>难度 1–7</span>
                  <input class="mono" type="number" min="1" max="7" v-model.number="currentStage.Difficulty" />
                </label>
                <label class="field">
                  <span>球场 1–5</span>
                  <input class="mono" type="number" min="1" max="5" v-model.number="currentStage.Stadium" />
                </label>
                <label class="field">
                  <span>结果条件</span>
                  <select v-model="currentStage.Condition"><option>获胜</option><option>不败</option><option>完赛</option></select>
                </label>
                <label class="field">
                  <span>天气</span>
                  <select v-model="currentStage.Weather"><option>晴</option><option>阴</option><option>雨</option><option>雪</option></select>
                </label>
                <label class="field">
                  <span>时段</span>
                  <select v-model="currentStage.TimeOfDay"><option>日间</option><option>夜间</option></select>
                </label>
                <label class="field"><span>最少进球</span><input class="mono" type="number" min="0" v-model.number="currentStage.Goals" /></label>
                <label class="field"><span>最低净胜</span><input class="mono" type="number" min="0" v-model.number="currentStage.Margin" /></label>
                <label class="field">
                  <span>最多失球</span>
                  <input
                    class="mono"
                    type="number"
                    min="0"
                    :value="currentStage.Against"
                    @input="currentStage.Against = ($event.target as HTMLInputElement).value === '' ? null : Number(($event.target as HTMLInputElement).value)"
                  />
                </label>
                <label class="field"><span>挑战上限 (0不限)</span><input class="mono" type="number" min="0" v-model.number="currentStage.Attempts" /></label>
                <label class="field"><span>首通 €</span><input class="mono" type="number" min="0" v-model.number="currentStage.First" /></label>
                <label class="field"><span>重复 €</span><input class="mono" type="number" min="0" v-model.number="currentStage.Repeat" /></label>
                <label class="field"><span>重复奖励上限</span><input class="mono" type="number" min="0" v-model.number="currentStage.Limit" /></label>
              </div>
              <div class="row" style="gap: 14px">
                <label class="row" style="font-weight: 700; cursor: pointer"><input type="checkbox" v-model="currentStage.Home" style="width: auto" />玩家主场</label>
                <label class="row" style="font-weight: 700; cursor: pointer"><input type="checkbox" v-model="currentStage.Extra" style="width: auto" />加时点球</label>
                <label class="row" style="font-weight: 700; cursor: pointer"><input type="checkbox" v-model="currentStage.Daily" style="width: auto" />每日刷新</label>
              </div>
              <div class="col" style="gap: 6px">
                <span class="kicker">前置关卡 (DAG)</span>
                <div class="row" style="gap: 6px">
                  <label
                    v-for="x in form.Stages.filter((o: any) => o.ID !== currentStage.ID)"
                    :key="x.ID"
                    class="pill muted"
                    style="cursor: pointer"
                  >
                    <input type="checkbox" :value="x.ID" v-model="currentStage.Requires" style="border: 0; padding: 0; width: auto" />
                    {{ x.Name }}
                  </label>
                </div>
              </div>
              <div class="grid" style="grid-template-columns: 1fr 1fr">
                <RewardPack title="首通奖励包" :pack="currentStage.FirstPack" :disabled="readonly" />
                <RewardPack title="重复奖励包" :pack="currentStage.RepeatPack" :disabled="readonly" />
              </div>
            </template>
            <div v-else class="col" style="align-items: center; padding: 36px">
              <button class="lime" @click="addStage()"><Plus />添加第 1 关</button>
            </div>
          </div>

          <div v-else-if="step === 'squad'" class="panel col" style="gap: 12px">
            <template v-if="currentStage">
              <div class="row between">
                <span class="kicker" style="color: var(--navy)">SQUAD · {{ currentStage.Name }} (11+7~9)</span>
                <div class="row">
                  <button
                    v-if="activeStage > 0"
                    class="sm"
                    @click="currentStage.Squad = JSON.parse(JSON.stringify(form.Stages[activeStage - 1].Squad))"
                  >
                    复制上一关阵容
                  </button>
                  <select @change="addSquadCard($event)">
                    <option value="">＋ 添加球员…</option>
                    <option v-for="c in store.cards" :key="c.ID" :value="c.ID">
                      {{ c.Versions.at(-1).Name }} · {{ c.Versions.at(-1).Pos }} · {{ c.Versions.at(-1).OVR }}
                    </option>
                  </select>
                </div>
              </div>
              <SquadBoard
                :s="currentStage"
                :result="preview?.candidate?.Stages?.[activeStage]"
                :readonly="readonly"
              />
            </template>
            <div v-else class="mono" style="padding: 24px">先添加关卡</div>
          </div>

          <div v-else class="panel col" style="gap: 12px">
            <VersionDiff
              v-if="preview"
              :before="latest"
              :after="preview.candidate"
              :references="preview.references"
            />
            <div v-else class="mono" style="color: var(--muted)">点击底栏「保存并试算」生成差异</div>
          </div>
        </div>
      </fieldset>

      <!-- Right sticky progression simulator -->
      <div class="wb-sticky panel dark col" style="gap: 12px">
        <span class="kicker" style="color: var(--lime)">PROGRESSION SIM</span>
        <select v-model="simPhase" style="background: rgba(255,255,255,0.1); color: #fff; border-color: var(--lime)">
          <option v-for="p in ['未开放', '首次进入', '部分通关', '已全通', '已过期']" :key="p" :value="p" style="color: #141625">
            {{ p }}
          </option>
        </select>

        <div class="col" style="gap: 6px">
          <div
            v-for="(s, n) in form.Stages"
            :key="s.ID"
            class="row between mono"
            style="font-size: 12px; padding: 6px 8px; background: rgba(255,255,255,0.06); border-radius: 6px"
          >
            <label class="row" style="gap: 6px; cursor: pointer">
              <input v-if="simPhase === '部分通关'" type="checkbox" :value="s.ID" v-model="simPassed" style="width: auto; border: 0" />
              <span>{{ Number(n) + 1 }}. {{ s.Name }}</span>
            </label>
            <span class="pill" :class="simStageState(s) === '可挑战' ? 'lime' : simStageState(s) === '首通已领' ? 'ok' : 'muted'" style="font-size: 9px">
              {{ simStageState(s) }}
            </span>
          </div>
        </div>

        <div style="border-top: 1px solid rgba(255,255,255,0.16); padding-top: 10px" class="col">
          <div class="row between mono" style="font-size: 12px">
            <span style="opacity: 0.7">首轮总 €</span>
            <b style="color: var(--lime)">€{{ firstTotalEUR.toLocaleString() }}</b>
          </div>
          <div v-if="preview?.summary" class="mono" style="font-size: 11px; opacity: 0.9">
            {{ preview.summary }}
          </div>
        </div>
      </div>
    </div>

    <div class="wb-footer">
      <div class="row">
        <span class="mono" style="font-size: 12px; color: var(--muted)">
          {{ dirty ? "● 未保存" : "✓ 已同步" }}
        </span>
      </div>
      <div class="row">
        <button v-if="store.can('content.edit') && !readonly" :disabled="store.busy" @click="saveDraft">保存草稿</button>
        <button v-if="!readonly" class="lime" :disabled="store.busy" @click="runPreview">保存并试算</button>
        <template v-if="preview && store.publishRight('events') && !readonly">
          <input v-model="reason" placeholder="发布原因 *" style="width: 180px" />
          <button class="navy" :disabled="store.busy || !reason.trim()" @click="publish">确认发布</button>
        </template>
      </div>
    </div>

    <AssetPickerModal v-model="pickerOpen" purpose="event" @select="onPickAsset" />
  </div>
</template>
