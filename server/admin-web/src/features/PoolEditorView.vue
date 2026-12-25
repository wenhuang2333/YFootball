<script setup lang="ts">
import { ref, computed, watch, onMounted } from "vue";
import { useRoute, useRouter } from "vue-router";
import { useAppStore } from "../app/store";
import ProbabilityStepper from "../components/ProbabilityStepper.vue";
import ScheduleEditor from "../components/ScheduleEditor.vue";
import AssetPickerModal from "../components/AssetPickerModal.vue";
import VersionDiff from "../components/VersionDiff.vue";
import {
  exactFractionPct,
  fmtPct,
  seriesBadgeClass,
  itemStatus,
  statusPillClass,
} from "../app/series";
import { ElMessage, ElDatePicker } from "element-plus";
import { ArrowLeft, ImagePlus, Search } from "lucide-vue-next";

const U = 10000000;
const route = useRoute();
const router = useRouter();
const store = useAppStore();

const itemId = computed(() => String(route.params.id || "new"));
const isNew = computed(() => itemId.value === "new");
const step = ref<"basic" | "prob" | "schedule">("prob");

const item = ref<any>({ Kind: "pools", ID: "new", Edit: 0, Versions: [] });
const form = ref<any>(defaultForm());
const preview = ref<any>(null);
const readonly = ref(false);
const dirty = ref(false);
const reason = ref("");
const probStep = ref(1);
const targetQ = ref("");
const normQ = ref("");
const observe = ref<Date>();
const pickerOpen = ref(false);
const conflict = ref<any>(null);

function defaultForm() {
  const t = store.now;
  return {
    Name: "",
    Intro: "",
    Rules: "",
    Asset: "",
    Sort: 0,
    Notice: new Date(t),
    Start: new Date(t + 3600000),
    End: new Date(t + 7 * 86400000),
    Price: 50000,
    Ten: 450000,
    Targets: [] as Array<{ ID: string; Rev: number; Units: number }>,
  };
}

const latest = computed(() => item.value?.Versions?.at(-1));
const normalList = computed(() => store.normal || []);
const n4 = computed(() => normalList.value.filter((x: any) => x.Units === 2).length);
const n5 = computed(() => normalList.value.length - n4.value);
const weight = computed(() => 2 * n4.value + n5.value);
const totalTarget = computed(() =>
  (form.value.Targets || []).reduce((a: number, t: any) => a + Number(t.Units || 0), 0),
);
const remUnits = computed(() => Math.max(0, U - totalTarget.value));
const maxTotalUnits = computed(() => U - weight.value);
const tenAnyRate = computed(() => {
  const p = totalTarget.value / U;
  return ((1 - Math.pow(1 - p, 10)) * 100).toFixed(5) + "%";
});
const fourStarFrac = computed(() => exactFractionPct(2 * remUnits.value, U * weight.value));
const fiveStarFrac = computed(() => exactFractionPct(remUnits.value, U * weight.value));

const targetCandidates = computed(() =>
  store.cards.filter((c: any) => {
    const v = c.Versions.at(-1);
    if (v.Series === "普通") return false;
    if (!targetQ.value) return true;
    return `${v.Name} ${v.Series} ${v.Code} ${c.ID}`.toLowerCase().includes(targetQ.value.toLowerCase());
  }),
);

const filteredOrdinary = computed(() =>
  normalList.value
    .filter((x: any) => {
      const v = store.data.items?.[x.ID]?.Versions?.[x.Rev - 1];
      if (!v) return false;
      if (!normQ.value) return true;
      return `${v.Name} ${v.Code} ${v.Pos}`.toLowerCase().includes(normQ.value.toLowerCase());
    })
    .slice(0, 60),
);

async function loadItem() {
  preview.value = null;
  conflict.value = null;
  reason.value = "";
  const copyId = route.query.copy ? String(route.query.copy) : "";
  if (isNew.value) {
    if (copyId && store.data.items?.[copyId]) {
      const src = await store.hydrate(store.data.items[copyId]);
      item.value = { Kind: "pools", ID: "new", Edit: 0, Versions: [] };
      form.value = JSON.parse(JSON.stringify(src.Draft || src.Versions.at(-1)));
    } else {
      item.value = { Kind: "pools", ID: "new", Edit: 0, Versions: [] };
      form.value = defaultForm();
    }
    readonly.value = false;
    dirty.value = false;
    return;
  }
  const existing = store.data.items?.[itemId.value];
  if (!existing) {
    router.replace("/pools");
    return;
  }
  const full = await store.hydrate(existing);
  item.value = full;
  form.value = JSON.parse(JSON.stringify(full.Draft || full.Versions.at(-1)));
  if (form.value.Asset) store.loadImage(form.value.Asset, 640);
  for (const t of form.value.Targets || []) {
    const a = store.data.items?.[t.ID]?.Versions?.[t.Rev - 1]?.Asset;
    if (a) store.loadImage(a, 180);
  }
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
watch(observe, () => (preview.value = null));
watch(
  () => item.value,
  () => {
    suppressDirty = true;
    queueMicrotask(() => (suppressDirty = false));
  },
  { immediate: true },
);

function addTarget(c: any) {
  if (totalTarget.value >= maxTotalUnits.value) {
    ElMessage.error("普通区预留不足");
    return;
  }
  form.value.Targets.push({ ID: c.ID, Rev: c.Versions.length, Units: 1 });
  const a = c.Versions.at(-1)?.Asset;
  if (a) store.loadImage(a, 180);
}

function cardVer(t: any) {
  return store.data.items?.[t.ID]?.Versions?.[t.Rev - 1] || {};
}

async function saveDraft(): Promise<boolean> {
  store.busy = true;
  try {
    const res = await store.api(`pools/${item.value.ID}/draft`, { Form: form.value }, item.value.Edit);
    item.value = { ...item.value, ...res, Draft: JSON.parse(JSON.stringify(form.value)) };
    dirty.value = false;
    await store.refresh();
    if (isNew.value) router.replace(`/pools/${res.ID}/edit`);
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
    preview.value = await store.api(
      `pools/${item.value.ID}/preview`,
      { Observe: observe.value },
      item.value.Edit,
    );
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
      `pools/${item.value.ID}/publish`,
      { Digest: preview.value.digest, Reason: reason.value.trim() },
      item.value.Edit,
    );
    await store.refresh();
    ElMessage.success("卡池已发布");
    router.push("/pools");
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
        <button class="sm" @click="router.push('/pools')"><ArrowLeft />卡池列表</button>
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
      <!-- Left steps -->
      <div class="panel wb-sticky wb-steps col" style="gap: 4px; padding: 10px">
        <button class="step-btn" :class="{ active: step === 'basic' }" @click="step = 'basic'">
          <span>基本资料</span><span class="dot" />
        </button>
        <button class="step-btn" :class="{ active: step === 'prob' }" @click="step = 'prob'">
          <span>成员与概率</span><span class="dot" />
        </button>
        <button class="step-btn" :class="{ active: step === 'schedule' }" @click="step = 'schedule'">
          <span>档期与定价</span><span class="dot" />
        </button>
      </div>

      <!-- Center -->
      <fieldset :disabled="readonly || !store.can('content.edit')" style="border: 0; padding: 0; margin: 0; min-width: 0">
        <div class="col" style="gap: 14px">
          <div v-if="step === 'basic'" class="panel col" style="gap: 12px">
            <div class="row between">
              <span class="kicker" style="color: var(--navy)">POOL META</span>
              <button class="sm lime" @click="pickerOpen = true"><ImagePlus />横幅 16:9</button>
            </div>
            <img v-if="store.getImage(form.Asset, 640)" :src="store.getImage(form.Asset, 640)" style="width: 100%; max-height: 220px; object-fit: cover; border-radius: 8px; border: 2px solid var(--navy)" />
            <div class="field-grid">
              <label class="field" style="grid-column: 1 / -1"><span>卡池名称 *</span><input v-model="form.Name" /></label>
              <label class="field"><span>排序值</span><input class="mono" type="number" v-model.number="form.Sort" /></label>
              <label class="field"><span>简介</span><input v-model="form.Intro" /></label>
              <label class="field" style="grid-column: 1 / -1"><span>规则说明</span><textarea v-model="form.Rules" /></label>
            </div>
          </div>

          <template v-else-if="step === 'prob'">
            <!-- Ordinary Roster (Auto) -->
            <div class="panel col" style="gap: 10px">
              <div class="row between">
                <div class="row">
                  <span class="kicker" style="color: var(--navy)">ORDINARY AUTO</span>
                  <span class="pill muted mono">4★ {{ n4 }}</span>
                  <span class="pill lavender mono">5★ {{ n5 }}</span>
                  <span class="pill navy mono">W = {{ weight }}</span>
                </div>
                <input v-model="normQ" placeholder="核对普通名单" style="width: 180px; padding: 4px 8px; font-size: 12px" />
              </div>
              <div v-if="!n4 || !n5" class="pill danger">缺少 4★ 或 5★ 普通母本，发布会被拦截</div>
              <div v-else class="row" style="gap: 6px; max-height: 110px; overflow: auto">
                <span v-for="x in filteredOrdinary" :key="x.ID" class="pill muted mono" style="font-size: 10px">
                  {{ cardVer(x).Name }} {{ x.Units === 2 ? "4★" : "5★" }}
                </span>
              </div>
            </div>

            <!-- Targets -->
            <div class="panel navy-edge col" style="gap: 12px">
              <div class="row between">
                <div class="row">
                  <span class="kicker" style="color: var(--navy)">TARGET CARDS · {{ form.Targets.length }}</span>
                  <select v-model.number="probStep" style="padding: 4px 8px; font-size: 12px">
                    <option v-for="s in [1, 100, 1000, 10000]" :key="s" :value="s">步长 {{ s / 1e5 }}%</option>
                  </select>
                </div>
                <div class="row nowrap" style="position: relative">
                  <Search style="position: absolute; left: 8px; opacity: 0.55" />
                  <input v-model="targetQ" placeholder="添加目标卡…" style="padding: 5px 8px 5px 28px; width: 200px" />
                </div>
              </div>

              <div class="row" style="gap: 6px; max-height: 92px; overflow: auto">
                <button
                  v-for="c in targetCandidates"
                  :key="c.ID"
                  class="sm"
                  :disabled="form.Targets.some((t: any) => t.ID === c.ID)"
                  @click="addTarget(c)"
                >
                  ＋ {{ c.Versions.at(-1).Name }} · {{ c.Versions.at(-1).Series }} · {{ c.Versions.at(-1).OVR }}
                </button>
                <span v-if="!targetCandidates.length" class="mono" style="font-size: 11px; color: var(--muted)">无已发布非普通卡</span>
              </div>

              <div class="table-wrap" style="box-shadow: none">
                <table class="table">
                  <thead>
                    <tr><th>卡</th><th>系列 / 标识</th><th>OVR</th><th>绝对概率 (←/→)</th><th></th></tr>
                  </thead>
                  <tbody>
                    <tr v-for="(t, n) in form.Targets" :key="t.ID">
                      <td style="width: 48px">
                        <div class="t-thumb" :class="`series-${cardVer(t).Series}`">
                          <img v-if="store.getImage(cardVer(t).Asset, 180)" :src="store.getImage(cardVer(t).Asset, 180)" />
                        </div>
                      </td>
                      <td>
                        <b>{{ cardVer(t).Name }}</b>
                        <div class="row" style="gap: 4px; margin-top: 2px">
                          <span class="pill" :class="seriesBadgeClass(cardVer(t).Series)" style="font-size: 9px">{{ cardVer(t).Series }}</span>
                          <span class="mono" style="font-size: 10px; color: var(--muted)">{{ cardVer(t).Code }} V{{ t.Rev }}</span>
                        </div>
                      </td>
                      <td class="mono" style="font-weight: 900">{{ cardVer(t).OVR }}</td>
                      <td>
                        <ProbabilityStepper
                          :units="t.Units"
                          :step="probStep"
                          :max-row-units="Math.max(1, maxTotalUnits - (totalTarget - t.Units))"
                          :disabled="readonly"
                          @update:units="t.Units = $event"
                        />
                      </td>
                      <td>
                        <button class="sm danger" @click="form.Targets.splice(Number(n), 1)">×</button>
                      </td>
                    </tr>
                    <tr v-if="!form.Targets.length">
                      <td colspan="5" style="text-align: center; padding: 24px" class="mono">添加至少 1 张目标卡</td>
                    </tr>
                  </tbody>
                </table>
              </div>
            </div>
          </template>

          <div v-else class="panel col" style="gap: 14px">
            <span class="kicker" style="color: var(--navy)">SCHEDULE & PRICING</span>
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
            <div class="field-grid">
              <label class="field">
                <span>单抽 €</span>
                <input class="mono" type="number" min="1" v-model.number="form.Price" />
              </label>
              <label class="field">
                <span>十连 € (0 关闭)</span>
                <input class="mono" type="number" min="0" v-model.number="form.Ten" />
              </label>
              <label class="field">
                <span>折合单价</span>
                <div class="mono" style="padding: 8px 10px; background: #f0eff9; border: 2px solid var(--border); border-radius: 7px; font-weight: 800">
                  {{ form.Ten ? `€${(form.Ten / 10).toLocaleString()}` : "DISABLED" }}
                </div>
              </label>
            </div>
          </div>

          <VersionDiff
            v-if="preview"
            :before="latest"
            :after="preview.candidate"
            :references="preview.references"
          />
        </div>
      </fieldset>

      <!-- Right sticky Player Disclosure Preview -->
      <div class="wb-sticky panel dark col" style="gap: 12px">
        <div class="row between">
          <span class="kicker" style="color: var(--lime)">PLAYER DISCLOSURE</span>
          <span v-if="preview?.state" class="pill violet">{{ preview.state }}</span>
        </div>

        <div class="disc-big">
          <span class="mono" style="font-size: 11px; opacity: 0.7">出货概率 T / U</span>
          <div class="mono" style="font-size: 32px; font-weight: 900; color: var(--lime)">
            {{ fmtPct(totalTarget) }}
          </div>
          <span class="mono" style="font-size: 11px; opacity: 0.8">十连 ≥1 张: {{ tenAnyRate }}</span>
        </div>

        <div class="col" style="gap: 6px; font-size: 12px">
          <div class="row between mono">
            <span style="opacity: 0.75">普通合计 R / U</span>
            <b>{{ fmtPct(remUnits) }}</b>
          </div>
          <div class="row between mono">
            <span style="opacity: 0.75">4★ 每张 (×2)</span>
            <span>≈ {{ fourStarFrac.approx }}</span>
          </div>
          <div class="mono" style="font-size: 10px; opacity: 0.55; text-align: right">{{ fourStarFrac.reduced }}</div>
          <div class="row between mono">
            <span style="opacity: 0.75">5★ 每张 (×1)</span>
            <span>≈ {{ fiveStarFrac.approx }}</span>
          </div>
          <div class="mono" style="font-size: 10px; opacity: 0.55; text-align: right">{{ fiveStarFrac.reduced }}</div>
        </div>

        <div style="border-top: 1px solid rgba(255,255,255,0.16); padding-top: 10px" class="col">
          <span class="mono" style="font-size: 10px; opacity: 0.7">观察时刻 (仅预览)</span>
          <el-date-picker v-model="observe" type="datetime" style="width: 100%" />
        </div>

        <div v-if="preview?.summary" class="mono" style="font-size: 11px; padding: 8px; border-radius: 6px; background: rgba(195,250,71,0.15); border: 1px solid var(--lime)">
          {{ preview.summary }}
        </div>
      </div>
    </div>

    <div class="wb-footer">
      <div class="row">
        <span class="mono" style="font-size: 12px; color: var(--muted)">
          {{ dirty ? "● 未保存" : "✓ 已同步" }} · U = 10,000,000
        </span>
      </div>
      <div class="row">
        <button v-if="store.can('content.edit') && !readonly" :disabled="store.busy" @click="saveDraft">保存草稿</button>
        <button v-if="!readonly" class="lime" :disabled="store.busy" @click="runPreview">保存并试算</button>
        <template v-if="preview && store.publishRight('pools') && !readonly">
          <input v-model="reason" placeholder="发布原因 *" style="width: 180px" />
          <button class="navy" :disabled="store.busy || !reason.trim()" @click="publish">确认发布</button>
        </template>
      </div>
    </div>

    <AssetPickerModal
      v-model="pickerOpen"
      purpose="banner"
      @select="form.Asset = $event.asset_id; store.loadImage($event.asset_id, 640)"
    />
  </div>
</template>

<style scoped>
.t-thumb {
  width: 36px;
  aspect-ratio: 3 / 4;
  border-radius: 4px;
  overflow: hidden;
  background: var(--navy-deep);
  border: 1.5px solid var(--s-edge, var(--navy));
}
.t-thumb img {
  width: 100%;
  height: 100%;
  object-fit: cover;
}
.disc-big {
  border: 1.5px solid rgba(195, 250, 71, 0.45);
  background: rgba(255, 255, 255, 0.05);
  border-radius: 8px;
  padding: 12px;
  display: flex;
  flex-direction: column;
  gap: 2px;
}
</style>
