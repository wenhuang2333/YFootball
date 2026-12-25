<script setup lang="ts">
import { ref, computed, watch } from "vue";
import { useAppStore } from "../app/store";
import { fmtTime, fmtDuration } from "../app/series";
import { ElMessage, ElDatePicker } from "element-plus";
import { Clock, AlertTriangle } from "lucide-vue-next";

const props = defineProps<{
  // Inline editor mode
  inline?: boolean;
  notice?: string | Date;
  start?: string | Date;
  end?: string | Date;
  itemId?: string;
  disabled?: boolean;
  // Modal action mode (reschedule | extend | pause | resume | end)
  modelValue?: boolean;
  mode?: "reschedule" | "extend" | "pause" | "resume" | "end";
  targetItem?: any;
}>();

const emit = defineEmits<{
  (e: "update:notice", v: Date): void;
  (e: "update:start", v: Date): void;
  (e: "update:end", v: Date): void;
  (e: "update:modelValue", v: boolean): void;
  (e: "done"): void;
}>();

const store = useAppStore();

// Inline helpers
const durationDays = computed(() => {
  const s = props.start ? new Date(props.start).getTime() : 0;
  const e = props.end ? new Date(props.end).getTime() : 0;
  if (!s || !e || e <= s) return 0;
  return Number(((e - s) / 86400000).toFixed(2));
});

const overlaps = computed(() => {
  const s = props.start ? new Date(props.start).getTime() : 0;
  const e = props.end ? new Date(props.end).getTime() : 0;
  if (!s || !e) return [];
  return store.schedule.filter((i: any) => {
    if (i.ID === props.itemId) return false;
    const v = i.Versions?.at(-1);
    return v && Date.parse(v.Start) < e && Date.parse(v.End) > s;
  });
});

function setDurationDays(days: number) {
  if (!props.start || !Number.isFinite(days) || days <= 0) return;
  const s = new Date(props.start).getTime();
  emit("update:end", new Date(s + days * 86400000));
}

// Modal action state
const mNotice = ref<Date>(new Date());
const mStart = ref<Date>(new Date());
const mEnd = ref<Date>(new Date());
const reason = ref("");
const plan = ref<any>(null);
const busy = ref(false);

watch(
  () => [props.modelValue, props.targetItem, props.mode],
  () => {
    if (!props.modelValue || !props.targetItem) return;
    const v = props.targetItem.Versions?.at(-1);
    if (!v) return;
    mNotice.value = new Date(v.Notice);
    mStart.value = new Date(v.Start);
    mEnd.value = new Date(v.End);
    if (props.mode === "extend") {
      mEnd.value = new Date(Date.parse(v.End) + 3 * 86400000);
    }
    reason.value = "";
    plan.value = null;
  },
);

watch([mNotice, mStart, mEnd], () => {
  plan.value = null;
});

const modeLabel = computed(() => {
  switch (props.mode) {
    case "reschedule":
      return "改期";
    case "extend":
      return "延期";
    case "pause":
      return "暂停";
    case "resume":
      return "恢复";
    case "end":
      return "提前结束";
    default:
      return "档期操作";
  }
});

async function runPreview() {
  if (!props.targetItem || !reason.value.trim()) {
    ElMessage.error("请填写原因");
    return;
  }
  busy.value = true;
  try {
    plan.value = await store.api(
      `${props.targetItem.Kind}/${props.targetItem.ID}/schedule-preview`,
      {
        Reason: reason.value.trim(),
        Form: {
          Notice: mNotice.value.toISOString(),
          Start: mStart.value.toISOString(),
          End: mEnd.value.toISOString(),
        },
      },
      props.targetItem.Control,
    );
  } catch (e: any) {
    ElMessage.error(e.message);
  } finally {
    busy.value = false;
  }
}

async function submitAction() {
  if (!props.targetItem || !props.mode) return;
  if (!reason.value.trim()) {
    ElMessage.error("请填写原因");
    return;
  }
  const needPlan = props.mode === "reschedule" || props.mode === "extend";
  if (needPlan && !plan.value) {
    await runPreview();
    return;
  }
  busy.value = true;
  try {
    const v = props.targetItem.Versions.at(-1);
    const payload: any = {
      Reason: reason.value.trim(),
      Form: {
        Notice: needPlan ? mNotice.value.toISOString() : v.Notice,
        Start: needPlan ? mStart.value.toISOString() : v.Start,
        End: needPlan ? mEnd.value.toISOString() : v.End,
      },
    };
    if (plan.value) payload.Digest = plan.value.digest;
    await store.api(
      `${props.targetItem.Kind}/${props.targetItem.ID}/${props.mode}`,
      payload,
      props.targetItem.Control,
    );
    await store.refresh();
    ElMessage.success(`${modeLabel.value}已提交`);
    emit("update:modelValue", false);
    emit("done");
  } catch (e: any) {
    ElMessage.error(e.message);
  } finally {
    busy.value = false;
  }
}
</script>

<template>
  <div v-if="inline" class="col" style="gap: 10px">
    <div class="row between">
      <div class="row">
        <span class="pill navy"><Clock style="width: 12px; height: 12px" />{{ fmtTime(store.now) }}</span>
        <span class="pill" :class="overlaps.length ? 'peach' : 'ok'">
          <AlertTriangle v-if="overlaps.length" style="width: 12px; height: 12px" />
          重叠 {{ overlaps.length }}
        </span>
      </div>
      <div class="row" style="gap: 4px">
        <button v-for="d in [7, 14, 30]" :key="d" class="sm" :disabled="disabled" @click="setDurationDays(d)">
          {{ d }}d
        </button>
      </div>
    </div>

    <div class="field-grid" style="grid-template-columns: repeat(auto-fit, minmax(210px, 1fr))">
      <label class="field">
        <span>预告 NOTICE</span>
        <el-date-picker
          :model-value="notice ? new Date(notice) : undefined"
          @update:model-value="$event && emit('update:notice', $event)"
          type="datetime"
          :disabled="disabled"
          :clearable="false"
          style="width: 100%"
        />
      </label>
      <label class="field">
        <span>开放 START</span>
        <el-date-picker
          :model-value="start ? new Date(start) : undefined"
          @update:model-value="$event && emit('update:start', $event)"
          type="datetime"
          :disabled="disabled"
          :clearable="false"
          style="width: 100%"
        />
      </label>
      <label class="field">
        <span>截止 END</span>
        <el-date-picker
          :model-value="end ? new Date(end) : undefined"
          @update:model-value="$event && emit('update:end', $event)"
          type="datetime"
          :disabled="disabled"
          :clearable="false"
          style="width: 100%"
        />
      </label>
      <label class="field">
        <span>时长 (天)</span>
        <input
          class="mono"
          type="number"
          step="0.5"
          min="0.1"
          :disabled="disabled"
          :value="durationDays"
          @change="setDurationDays(Number(($event.target as HTMLInputElement).value))"
        />
      </label>
    </div>

    <div v-if="overlaps.length" class="row" style="gap: 6px">
      <span v-for="o in overlaps" :key="o.ID" class="pill peach">
        {{ o.Draft?.Name || o.Versions.at(-1).Name }}
      </span>
    </div>
  </div>

  <el-dialog
    v-else
    :model-value="modelValue"
    @update:model-value="emit('update:modelValue', $event)"
    :title="`${modeLabel} · ${targetItem?.Draft?.Name || targetItem?.Versions?.at(-1)?.Name || ''}`"
    width="min(560px, 94vw)"
  >
    <div class="col">
      <div class="row between">
        <span class="pill navy"><Clock style="width: 12px; height: 12px" />SRV {{ fmtTime(store.now) }}</span>
        <span class="mono" style="font-size: 11px; color: var(--muted)">
          control_rev {{ targetItem?.Control }}
        </span>
      </div>

      <template v-if="mode === 'reschedule' || mode === 'extend'">
        <div class="field-grid" style="grid-template-columns: 1fr">
          <label v-if="mode === 'reschedule'" class="field">
            <span>预告 NOTICE</span>
            <el-date-picker v-model="mNotice" type="datetime" :clearable="false" style="width: 100%" />
          </label>
          <label v-if="mode === 'reschedule'" class="field">
            <span>开放 START</span>
            <el-date-picker v-model="mStart" type="datetime" :clearable="false" style="width: 100%" />
          </label>
          <label class="field">
            <span>截止 END</span>
            <el-date-picker v-model="mEnd" type="datetime" :clearable="false" style="width: 100%" />
          </label>
        </div>
        <div v-if="mode === 'extend'" class="row" style="gap: 6px">
          <button
            v-for="d in [1, 3, 7, 14]"
            :key="d"
            class="sm"
            @click="mEnd = new Date(Date.parse(targetItem.Versions.at(-1).End) + d * 86400000)"
          >
            +{{ d }}d
          </button>
        </div>
        <div v-if="plan" class="panel" style="background: #f0eff9; box-shadow: none; padding: 10px">
          <div class="mono" style="font-size: 12px; display: flex; flex-direction: column; gap: 4px">
            <div>原: {{ plan.before.map(fmtTime).join(" → ") }}</div>
            <div style="color: var(--navy); font-weight: 700">新: {{ plan.after.map(fmtTime).join(" → ") }}</div>
            <div>时长 {{ fmtDuration(mEnd.getTime() - mStart.getTime()) }} · 重叠 {{ plan.overlaps?.join("、") || "0" }}</div>
          </div>
        </div>
      </template>

      <label class="field">
        <span>操作原因 *</span>
        <input v-model="reason" placeholder="必填审计原因" />
      </label>
    </div>

    <template #footer>
      <div class="row end">
        <button @click="emit('update:modelValue', false)">取消</button>
        <button
          v-if="(mode === 'reschedule' || mode === 'extend') && !plan"
          class="lime"
          :disabled="busy || !reason.trim()"
          @click="runPreview"
        >
          校验预览
        </button>
        <button
          v-else
          :class="mode === 'end' ? 'danger' : 'navy'"
          :disabled="busy || !reason.trim()"
          @click="submitAction"
        >
          确认{{ modeLabel }}
        </button>
      </div>
    </template>
  </el-dialog>
</template>
