<script setup lang="ts">
import { ref, computed, onUnmounted } from "vue";
import { presets } from "../formations";
import { useAppStore } from "../app/store";

const props = defineProps<{
  s: any;
  result?: any;
  readonly?: boolean;
}>();

const store = useAppStore();
const index = ref(0);
const selected = ref<number[]>([]);
const pitchRef = ref<HTMLElement | null>(null);
const x = computed(() => props.s.Squad[index.value]);

const playerOf = (v: any) => store.data.items?.[v.ID]?.Versions?.[v.Rev - 1] || {};

function applyPreset(k: string) {
  if (props.readonly) return;
  props.s.Squad.slice(0, 11).forEach((v: any, n: number) => {
    [v.Pos, v.X, v.Y] = presets[k][n];
  });
}

let draggingSlot = -1;
function startDrag(slotIdx: number, e: PointerEvent) {
  index.value = slotIdx;
  if (props.readonly || slotIdx === 0 || slotIdx >= 11) return;
  e.preventDefault();
  draggingSlot = slotIdx;
  window.addEventListener("pointermove", onMove);
  window.addEventListener("pointerup", onUp);
}

function onMove(e: PointerEvent) {
  if (draggingSlot <= 0 || !pitchRef.value) return;
  const b = pitchRef.value.getBoundingClientRect();
  const y = Math.round(Math.max(4, Math.min(96, ((e.clientX - b.left) * 100) / b.width)));
  const px = Math.round(Math.max(10, Math.min(94, 100 - ((e.clientY - b.top) * 100) / b.height)));
  props.s.Squad[draggingSlot].X = px;
  props.s.Squad[draggingSlot].Y = y;
}

function onUp() {
  draggingSlot = -1;
  window.removeEventListener("pointermove", onMove);
  window.removeEventListener("pointerup", onUp);
}

onUnmounted(onUp);

function copyBatch() {
  if (!x.value) return;
  for (const n of selected.value) {
    const v = props.s.Squad[n];
    if (v && n !== index.value) {
      for (const k of ["Energy", "Arrow", "OverrideV", "OverrideD", "Instruction"]) {
        v[k] = JSON.parse(JSON.stringify(x.value[k] ?? ""));
      }
    }
  }
}

function setOverride(key: string, n: number, e: Event) {
  const raw = (e.target as HTMLInputElement).value;
  if (raw === "") delete x.value[key][n];
  else x.value[key][n] = Number(raw);
}
</script>

<template>
  <div class="sb-wrap">
    <div class="sb-left">
      <div class="row" style="gap: 4px">
        <button
          v-for="(_, k) in presets"
          :key="k"
          class="sm"
          :disabled="readonly"
          @click="applyPreset(String(k))"
        >
          {{ k }}
        </button>
      </div>

      <div ref="pitchRef" class="sb-pitch">
        <svg v-if="result?.Analysis" viewBox="0 0 100 100" preserveAspectRatio="none" class="sb-svg">
          <line
            v-for="(link, li) in result.Analysis.Links?.filter((l: any) => l.To === index) || []"
            :key="li"
            :x1="s.Squad[link.From]?.Y"
            :x2="s.Squad[link.To]?.Y"
            :y1="100 - s.Squad[link.From]?.X"
            :y2="100 - s.Squad[link.To]?.X"
            :stroke="link.Gain >= 0.032 ? '#c3fa47' : link.Gain >= 0.018 ? '#ffafce' : '#c2b2ff'"
            stroke-width="0.9"
            stroke-linecap="round"
          />
        </svg>
        <button
          v-for="(v, n) in s.Squad.slice(0, 11)"
          :key="n"
          class="sb-node mono"
          :class="{ active: n === index, gk: n === 0 }"
          :style="{ left: `${v.Y}%`, top: `${100 - v.X}%` }"
          @pointerdown="startDrag(Number(n), $event)"
        >
          <b>{{ Number(n) + 1 }}</b> {{ v.Pos }}
          <span v-if="result?.Squad?.[n]?.Score" class="sb-score">{{ result.Squad[n].Score }}</span>
        </button>
      </div>

      <div class="row between mono" style="font-size: 12px">
        <span>{{ s.Squad.length }} / 20</span>
        <span class="pill navy">{{ result ? `${result.Formation} · PWR ${result.Power}` : "待试算" }}</span>
      </div>

      <div v-if="result?.Analysis" class="row" style="gap: 6px">
        <span
          v-for="(label, k) in { Attack: 'ATT', Midfield: 'MID', Defense: 'DEF', Keeper: 'GK', Chemistry: 'CHM' }"
          :key="k"
          class="pill"
          :class="k === 'Chemistry' ? 'violet' : 'muted'"
        >
          {{ label }} {{ result.Analysis[k]?.toFixed(k === "Chemistry" ? 2 : 1) }}
        </span>
      </div>

      <div class="field-grid" style="grid-template-columns: 1fr 1fr">
        <label class="field">
          <span>队长</span>
          <select v-model="s.Captain" :disabled="readonly">
            <option v-for="(p, n) in s.Squad.slice(0, 11)" :key="n" :value="Number(n)">
              {{ playerOf(p).Name || Number(n) + 1 }}
            </option>
          </select>
        </label>
        <label class="field">
          <span>定位球</span>
          <select v-model="s.Kicker" :disabled="readonly">
            <option v-for="(p, n) in s.Squad.slice(0, 11)" :key="n" :value="Number(n)">
              {{ playerOf(p).Name || Number(n) + 1 }}
            </option>
          </select>
        </label>
      </div>

      <div class="col" style="gap: 6px">
        <div
          v-for="(label, n) in ['宽度', '压迫', '防线', '攻守']"
          :key="n"
          class="row between nowrap"
          style="font-size: 12px"
        >
          <span class="mono" style="width: 44px">{{ label }}</span>
          <input
            type="range"
            min="0"
            max="100"
            style="flex: 1; padding: 0; border: 0; accent-color: var(--violet)"
            :disabled="readonly"
            v-model.number="s.Tactics[n]"
          />
          <b class="mono" style="width: 28px; text-align: right">{{ s.Tactics[n] }}</b>
        </div>
      </div>
    </div>

    <div class="sb-right" v-if="x">
      <div class="row between">
        <select v-model="index" style="flex: 1">
          <option v-for="(p, n) in s.Squad" :key="n" :value="Number(n)">
            #{{ Number(n) + 1 }} {{ Number(n) >= 11 ? "[替]" : "" }} {{ playerOf(p).Name }} · {{ p.Pos }}
          </option>
        </select>
        <button class="sm danger" :disabled="readonly" @click="s.Squad.splice(index, 1); index = Math.max(0, index - 1)">
          移出
        </button>
      </div>

      <div v-if="result?.Squad?.[index]" class="row" style="gap: 6px">
        <span class="pill lime">OVR {{ result.Squad[index].OVR }}</span>
        <span class="pill navy">SLOT {{ result.Squad[index].Score }}</span>
        <span class="pill lavender">FIT {{ result.Squad[index].Fit }}</span>
        <span class="pill violet">CHM {{ result.Squad[index].Chemistry?.toFixed(2) }}</span>
        <span class="pill pink">AURA {{ (result.Squad[index].Aura * 100).toFixed(1) }}%</span>
      </div>

      <div class="field-grid" style="grid-template-columns: repeat(4, minmax(72px, 1fr))">
        <label class="field">
          <span>修订</span>
          <select v-model="x.Rev" :disabled="readonly">
            <option v-for="(_, n) in store.data.items?.[x.ID]?.Versions || []" :key="n" :value="Number(n) + 1">
              V{{ Number(n) + 1 }}
            </option>
          </select>
        </label>
        <label class="field">
          <span>星级</span>
          <input class="mono" type="number" min="1" max="5" :disabled="readonly" v-model.number="x.Stars" />
        </label>
        <label class="field">
          <span>等级</span>
          <input class="mono" type="number" min="1" max="99" :disabled="readonly" v-model.number="x.Level" />
        </label>
        <label class="field">
          <span>突破</span>
          <input class="mono" type="number" min="0" max="5" :disabled="readonly" v-model.number="x.BT" />
        </label>
        <label class="field">
          <span>名望</span>
          <input class="mono" type="number" min="0" :disabled="readonly" v-model.number="x.Fame" />
        </label>
        <label class="field">
          <span>精力%</span>
          <input class="mono" type="number" min="0" max="100" :disabled="readonly" v-model.number="x.Energy" />
        </label>
        <label class="field">
          <span>箭头1-5</span>
          <input class="mono" type="number" min="1" max="5" :disabled="readonly" v-model.number="x.Arrow" />
        </label>
        <label class="field">
          <span>指令</span>
          <input :disabled="readonly" v-model="x.Instruction" />
        </label>
      </div>

      <details>
        <summary class="sb-sum">V30 覆盖 ({{ Object.keys(x.OverrideV || {}).length }})</summary>
        <div class="sb-attrs">
          <label v-for="(label, n) in store.dict.V" :key="n" class="field">
            <span>{{ label }}</span>
            <input
              class="mono"
              type="number"
              :disabled="readonly"
              :placeholder="`${playerOf(x).V?.[n]?.toFixed(0) ?? '—'}→${result?.Squad?.[index]?.V?.[n]?.toFixed(0) ?? '?'}`"
              :value="x.OverrideV?.[n]"
              @change="setOverride('OverrideV', Number(n), $event)"
            />
          </label>
        </div>
      </details>

      <details>
        <summary class="sb-sum">D232 覆盖 ({{ Object.keys(x.OverrideD || {}).length }})</summary>
        <button class="sm" style="margin: 6px 0" :disabled="readonly" @click="x.OverrideD = {}">还原 D232</button>
        <div class="sb-attrs">
          <label v-for="(label, n) in store.dict.D" :key="n" class="field">
            <span>D{{ n }} {{ label }}</span>
            <input
              class="mono"
              type="number"
              :disabled="readonly"
              :placeholder="String(result?.Squad?.[index]?.D?.[n]?.toFixed(0) ?? '自动')"
              :value="x.OverrideD?.[n]"
              @change="setOverride('OverrideD', Number(n), $event)"
            />
          </label>
        </div>
      </details>

      <details>
        <summary class="sb-sum">批量复制至其他槽位</summary>
        <div class="row" style="gap: 6px; padding: 8px 0">
          <label v-for="(v, n) in s.Squad" :key="n" class="pill muted" style="cursor: pointer">
            <input type="checkbox" :value="n" v-model="selected" style="border: 0; padding: 0; width: auto" />
            {{ playerOf(v).Name }}
          </label>
        </div>
        <button class="sm violet" :disabled="readonly || !selected.length" @click="copyBatch">
          复制精力/箭头/指令/覆盖
        </button>
      </details>
    </div>
  </div>
</template>

<style scoped>
.sb-wrap {
  display: grid;
  grid-template-columns: 330px minmax(0, 1fr);
  gap: 16px;
  align-items: start;
}
.sb-left,
.sb-right {
  display: flex;
  flex-direction: column;
  gap: 10px;
  min-width: 0;
}
.sb-pitch {
  position: relative;
  width: 100%;
  aspect-ratio: 0.82;
  border-radius: 10px;
  border: 2px solid var(--navy);
  box-shadow: 4px 4px 0 var(--violet);
  background:
    linear-gradient(transparent 49.6%, rgba(255, 255, 255, 0.55) 50%, transparent 50.4%),
    radial-gradient(circle at 50% 50%, transparent 14%, rgba(255, 255, 255, 0.3) 14.5%, transparent 15%),
    repeating-linear-gradient(180deg, #0f2c3f 0 12.5%, #12364d 12.5% 25%);
  overflow: hidden;
  user-select: none;
}
.sb-svg {
  position: absolute;
  inset: 0;
  width: 100%;
  height: 100%;
  pointer-events: none;
}
.sb-node {
  position: absolute;
  transform: translate(-50%, -50%);
  padding: 3px 6px;
  font-size: 11px;
  border-radius: 6px;
  background: #ffffff;
  color: var(--navy);
  border: 2px solid var(--navy);
  cursor: grab;
  gap: 3px;
}
.sb-node.gk {
  background: var(--peach);
  cursor: pointer;
}
.sb-node.active {
  background: var(--lime);
  box-shadow: 0 0 0 3px rgba(108, 62, 245, 0.65);
  z-index: 4;
}
.sb-score {
  background: var(--navy);
  color: var(--lime);
  padding: 0 4px;
  border-radius: 4px;
  font-size: 10px;
}
.sb-sum {
  cursor: pointer;
  padding: 8px 10px;
  background: #f0eff9;
  border: 1.5px solid var(--navy);
  border-radius: 7px;
  font: 700 12px/1 var(--font-mono);
}
.sb-attrs {
  display: grid;
  grid-template-columns: repeat(auto-fill, minmax(110px, 1fr));
  gap: 6px;
  max-height: 220px;
  overflow: auto;
  padding: 8px 0;
}
@media (max-width: 960px) {
  .sb-wrap {
    grid-template-columns: 1fr;
  }
}
</style>
