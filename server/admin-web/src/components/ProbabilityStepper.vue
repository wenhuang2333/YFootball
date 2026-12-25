<script setup lang="ts">
import { onUnmounted } from "vue";
import { parseProbUnits, fmtPct } from "../app/series";
import { ElMessage } from "element-plus";

const props = defineProps<{
  units: number;
  step: number;
  maxRowUnits: number;
  disabled?: boolean;
}>();

const emit = defineEmits<{
  (e: "update:units", val: number): void;
}>();

let timer: number | undefined;
function stop() {
  if (timer) {
    window.clearTimeout(timer);
    timer = undefined;
  }
}
function startHold(dir: -1 | 1) {
  stop();
  const tick = () => {
    const next = props.units + dir * props.step;
    if (props.disabled || next < 1 || next > props.maxRowUnits) {
      stop();
      return;
    }
    emit("update:units", next);
    timer = window.setTimeout(tick, 80);
  };
  timer = window.setTimeout(tick, 420);
}
function clickStep(dir: -1 | 1) {
  const next = props.units + dir * props.step;
  if (next >= 1 && next <= props.maxRowUnits) emit("update:units", next);
}
function onInput(e: Event) {
  const el = e.target as HTMLInputElement;
  const parsed = parseProbUnits(el.value);
  if (parsed === null || parsed > props.maxRowUnits) {
    const gap = Math.max(0, props.maxRowUnits);
    ElMessage.error(`5位小数 · 区间 0.00001–${fmtPct(gap)}`);
    el.value = (props.units / 1e5).toFixed(5);
    return;
  }
  emit("update:units", parsed);
}
onUnmounted(stop);
</script>

<template>
  <div class="ps-wrap">
    <button
      class="sm"
      :disabled="disabled || units - step < 1"
      @pointerdown="startHold(-1)"
      @pointerup="stop"
      @pointerleave="stop"
      @click="clickStep(-1)"
    >
      −
    </button>
    <div class="ps-input">
      <input
        class="mono"
        type="text"
        inputmode="decimal"
        :disabled="disabled"
        :value="(units / 1e5).toFixed(5)"
        @change="onInput"
        @keydown.left.prevent="clickStep(-1)"
        @keydown.right.prevent="clickStep(1)"
      />
      <span class="mono">%</span>
    </div>
    <button
      class="sm"
      :disabled="disabled || units + step > maxRowUnits"
      @pointerdown="startHold(1)"
      @pointerup="stop"
      @pointerleave="stop"
      @click="clickStep(1)"
    >
      ＋
    </button>
  </div>
</template>

<style scoped>
.ps-wrap {
  display: inline-flex;
  align-items: center;
  gap: 4px;
}
.ps-input {
  position: relative;
  display: inline-flex;
  align-items: center;
}
.ps-input input {
  width: 112px;
  padding: 5px 22px 5px 8px;
  text-align: right;
  font-weight: 700;
  font-size: 13px;
}
.ps-input span {
  position: absolute;
  right: 7px;
  font-size: 12px;
  font-weight: 700;
  color: var(--muted);
  pointer-events: none;
}
</style>
