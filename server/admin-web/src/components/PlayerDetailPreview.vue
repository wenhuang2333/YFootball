<script setup lang="ts">
import { ref, computed, watch } from "vue";
import { useAppStore } from "../app/store";
import CardPreview from "./CardPreview.vue";
import { seriesBadgeClass, type OvrSafe } from "../app/series";

const props = defineProps<{
  modelValue: boolean;
  player: any;
  levels?: any[];
  ovr?: number;
  ovrSafe?: OvrSafe;
  effect?: string;
  showPos?: boolean;
}>();

const emit = defineEmits<{
  (e: "update:modelValue", v: boolean): void;
}>();

const store = useAppStore();
const tab = ref<"attrs" | "pos" | "growth" | "meta">("attrs");

const V = computed<string[]>(() => store.dict.V || []);
const vals = computed<number[]>(() => props.player?.V || Array(30).fill(0));
const isGK = computed(() => props.player?.Pos === "GK");

const groups = computed(() => {
  const atk = [0, 1, 2, 3, 4].map((i) => ({ i, name: V.value[i], v: Math.round(vals.value[i] || 0) }));
  const pass = [5, 6, 7, 8, 9].map((i) => ({ i, name: V.value[i], v: Math.round(vals.value[i] || 0) }));
  const drib = [10, 11, 12, 13].map((i) => ({ i, name: V.value[i], v: Math.round(vals.value[i] || 0) }));
  const phy = [14, 15, 16, 17, 26].map((i) => ({ i, name: V.value[i], v: Math.round(vals.value[i] || 0) }));
  const def = [18, 19, 20, 21, 27, 28].map((i) => ({ i, name: V.value[i], v: Math.round(vals.value[i] || 0) }));
  const gk = [22, 23, 24, 25, 29].map((i) => ({ i, name: V.value[i], v: Math.round(vals.value[i] || 0) }));
  if (isGK.value) {
    return [
      [
        { title: "门将", items: gk },
        { title: "身体", items: phy },
      ],
      [
        { title: "传控", items: pass },
        { title: "防守", items: def },
      ],
      [
        { title: "盘带", items: drib },
        { title: "进攻", items: atk },
      ],
    ];
  }
  return [
    [
      { title: "进攻", items: atk },
      { title: "传控", items: pass },
    ],
    [
      { title: "盘带", items: drib },
      { title: "身体", items: phy },
    ],
    [
      { title: "防守", items: def },
      { title: "门将", items: gk },
    ],
  ];
});

function tierColor(n: number) {
  if (n >= 95) return "#c3fa47";
  if (n >= 85) return "#9ef0a2";
  if (n >= 75) return "#c2b2ff";
  if (n >= 60) return "#e2e8f0";
  return "#94a3b8";
}

// 13-zone pitch coordinates (top = attack)
const pitchCoords: Record<string, [number, number]> = {
  CF: [50, 14],
  SS: [50, 26],
  LWF: [18, 20],
  RWF: [82, 20],
  AMF: [50, 38],
  LMF: [16, 48],
  CMF: [50, 52],
  RMF: [84, 48],
  DMF: [50, 66],
  LB: [18, 78],
  CB: [50, 80],
  RB: [82, 78],
  GK: [50, 92],
};

function famStyle(level: number) {
  if (level === 3) return { fill: "#c3fa47", color: "#091130" };
  if (level === 2) return { fill: "#8b5cf6", color: "#ffffff" };
  if (level === 1) return { fill: "#334155", color: "#e2e8f0" };
  return { fill: "rgba(15,29,77,0.45)", color: "#64748b" };
}

watch(
  () => props.modelValue,
  (open) => {
    if (open) tab.value = "attrs";
  },
);

function onKey(e: KeyboardEvent) {
  if (!props.modelValue) return;
  const order: Array<"attrs" | "pos" | "growth" | "meta"> = ["attrs", "pos", "growth", "meta"];
  const idx = order.indexOf(tab.value);
  if (e.key === "ArrowRight" || e.key === "e") tab.value = order[(idx + 1) % 4];
  if (e.key === "ArrowLeft" || e.key === "q") tab.value = order[(idx + 3) % 4];
}
</script>

<template>
  <el-dialog
    :model-value="modelValue"
    @update:model-value="emit('update:modelValue', $event)"
    width="min(1160px, 96vw)"
    class="pdp-dialog"
    :show-close="true"
  >
    <div v-if="player" class="pdp-shell" tabindex="0" @keydown="onKey">
      <div class="pdp-left">
        <CardPreview
          :asset-id="player.Asset"
          :series="player.Series"
          :ovr="ovr ?? player.OVR ?? '—'"
          :pos="player.Pos"
          :ink="player.Ink || 'white'"
          :show-pos="showPos"
          :effect="effect || 'none'"
          :ovr-safe="ovrSafe"
          :width="240"
        />

        <div class="pdp-pitch">
          <div class="pitch-line" style="top: 50%" />
          <div class="pitch-circle" />
          <div
            v-for="(coord, pos) in pitchCoords"
            :key="pos"
            class="pitch-zone mono"
            :style="{
              left: `${coord[0]}%`,
              top: `${coord[1]}%`,
              background: famStyle(player.Familiar?.[pos] ?? 0).fill,
              color: famStyle(player.Familiar?.[pos] ?? 0).color,
            }"
          >
            {{ pos }}
          </div>
        </div>
      </div>

      <div class="pdp-right">
        <div class="row between">
          <div class="row" style="gap: 10px">
            <h2 style="margin: 0; font-size: 28px; letter-spacing: -0.02em">{{ player.Name || "—" }}</h2>
            <span class="pill lime">{{ player.Pos }}</span>
            <span class="pill" :class="seriesBadgeClass(player.Series)">{{ player.Series }}</span>
          </div>
          <span class="mono" style="opacity: 0.7; font-size: 12px">{{ player.Code || "—" }}</span>
        </div>

        <div class="row mono" style="font-size: 12px; opacity: 0.85; gap: 14px">
          <span>{{ player.Nation || "—" }}</span>
          <span>{{ player.Club || "—" }}</span>
          <span>{{ player.Age }}岁</span>
          <span>{{ player.Height }}cm / {{ player.Weight }}kg</span>
          <span>{{ player.Foot === "L" ? "左脚" : "右脚" }}</span>
          <span>{{ player.Stars || 5 }}★</span>
          <span>逆足 {{ player.Weak }}/5 · {{ player.Usage }}/5</span>
          <span>抗伤 {{ player.Health }} · 稳 {{ player.Stability }}</span>
        </div>

        <div class="pdp-tabs">
          <button
            v-for="[k, label] in [
              ['attrs', '能力'],
              ['pos', '位置与技能'],
              ['growth', '成长与名望'],
              ['meta', '发行资料'],
            ]"
            :key="k"
            :class="tab === k ? 'active' : ''"
            @click="tab = k as any"
          >
            {{ label }}
          </button>
          <span class="mono" style="margin-left: auto; font-size: 11px; opacity: 0.55">← / →</span>
        </div>

        <div v-if="tab === 'attrs'" class="pdp-attr-cols">
          <div v-for="(col, ci) in groups" :key="ci" class="pdp-attr-col">
            <div v-for="grp in col" :key="grp.title" class="pdp-grp">
              <div class="pdp-grp-title">{{ grp.title }}</div>
              <div v-for="it in grp.items" :key="it.i" class="pdp-stat">
                <span>{{ it.name }}</span>
                <b class="mono" :style="{ color: tierColor(it.v) }">{{ it.v }}</b>
              </div>
            </div>
          </div>
        </div>

        <div v-else-if="tab === 'pos'" class="col" style="gap: 14px">
          <div>
            <div class="pdp-grp-title">天生技能 ({{ player.Innate?.length || 0 }})</div>
            <div class="row" style="gap: 6px; margin-top: 6px">
              <span v-for="s in player.Innate || []" :key="s" class="pill lime">{{ s }}</span>
              <span v-if="!player.Innate?.length" class="mono" style="opacity: 0.5">—</span>
            </div>
          </div>
          <div>
            <div class="pdp-grp-title">后天学习白名单 ({{ player.Learn?.length || 0 }} / 3槽)</div>
            <div class="row" style="gap: 6px; margin-top: 6px">
              <span v-for="s in player.Learn || []" :key="s" class="pill lavender">{{ s }}</span>
              <span v-if="!player.Learn?.length" class="mono" style="opacity: 0.6">不可学习</span>
            </div>
          </div>
          <div>
            <div class="pdp-grp-title">AI 特性 ({{ player.AI?.length || 0 }})</div>
            <div class="row" style="gap: 6px; margin-top: 6px">
              <span v-for="s in player.AI || []" :key="s" class="pill violet">{{ s }}</span>
              <span v-if="!player.AI?.length" class="mono" style="opacity: 0.5">—</span>
            </div>
          </div>
        </div>

        <div v-else-if="tab === 'growth'" class="col" style="gap: 12px">
          <div class="row mono" style="gap: 16px; font-size: 13px">
            <span>CAP <b>{{ player.Cap }}</b></span>
            <span>PTS/LV <b>{{ (player.Points || 0) / 2 }}</b></span>
            <span>MUL <b>{{ ((player.Mul || 0) / 10000).toFixed(2) }}×</b></span>
            <span>PLAN <b>{{ player.Plan || "—" }}</b></span>
          </div>
          <div v-if="levels?.length" class="pdp-levels">
            <div v-for="lv in levels" :key="`${lv.等级}-${lv.突破}`" class="pdp-level-card">
              <div class="mono" style="font-size: 11px; opacity: 0.7">LV.{{ lv.等级 }} · +{{ lv.突破 }}</div>
              <div class="mono" style="font-size: 32px; font-weight: 900; color: var(--lime)">{{ lv.总评 }}</div>
              <div class="mono" style="font-size: 11px">€{{ lv.身价?.toLocaleString() }} / €{{ lv.月薪?.toLocaleString() }}</div>
            </div>
          </div>
        </div>

        <div v-else class="grid" style="grid-template-columns: repeat(2, 1fr); gap: 10px">
          <div class="pdp-kv"><span>PERSON</span><b class="mono">{{ player.Person || "—" }}</b></div>
          <div class="pdp-kv"><span>EDITION</span><b class="mono">{{ player.Code || "—" }}</b></div>
          <div class="pdp-kv"><span>SEASON</span><b class="mono">{{ player.Season || "—" }}</b></div>
          <div class="pdp-kv"><span>CHANNEL</span><b>{{ player.History ? "仅限时池" : player.Academy ? "限时池 + 青训极稀有" : "限时池 / 普通" }}</b></div>
          <div class="pdp-kv"><span>ART_MODE</span><b class="mono">{{ player.ArtMode || "FULL_ART" }}</b></div>
          <div class="pdp-kv"><span>VALUE / WAGE</span><b class="mono">€{{ (player.ValueEUR || 0).toLocaleString() }} / €{{ (player.Salary || 0).toLocaleString() }}</b></div>
          <div class="pdp-kv" style="grid-column: 1 / -1"><span>INTRO</span><b>{{ player.Intro || "—" }}</b></div>
        </div>
      </div>
    </div>
  </el-dialog>
</template>

<style scoped>
:deep(.pdp-dialog .el-dialog__body) {
  padding: 0;
}
.pdp-shell {
  display: grid;
  grid-template-columns: 260px minmax(0, 1fr);
  gap: 24px;
  padding: 24px;
  background:
    radial-gradient(circle at 80% 10%, rgba(108, 62, 245, 0.25), transparent 45%),
    linear-gradient(155deg, #091130, #0f1d4d 65%, #1c1049);
  color: #f4f6fc;
  border-radius: 8px;
  min-height: 540px;
  outline: none;
}
.pdp-left {
  display: flex;
  flex-direction: column;
  gap: 14px;
  align-items: center;
}
.pdp-pitch {
  position: relative;
  width: 240px;
  aspect-ratio: 4 / 3;
  border-radius: 8px;
  background: linear-gradient(180deg, rgba(19, 64, 48, 0.8), rgba(11, 38, 30, 0.9));
  border: 1.5px solid rgba(195, 250, 71, 0.35);
  overflow: hidden;
}
.pitch-line {
  position: absolute;
  left: 0;
  right: 0;
  height: 1px;
  background: rgba(255, 255, 255, 0.25);
}
.pitch-circle {
  position: absolute;
  left: 50%;
  top: 50%;
  width: 44px;
  height: 44px;
  border-radius: 999px;
  border: 1px solid rgba(255, 255, 255, 0.25);
  transform: translate(-50%, -50%);
}
.pitch-zone {
  position: absolute;
  transform: translate(-50%, -50%);
  padding: 2px 4px;
  border-radius: 4px;
  font-size: 9px;
  font-weight: 800;
}
.pdp-right {
  display: flex;
  flex-direction: column;
  gap: 16px;
}
.pdp-tabs {
  display: flex;
  gap: 4px;
  border-bottom: 1.5px solid rgba(255, 255, 255, 0.16);
  padding-bottom: 8px;
  align-items: center;
}
.pdp-tabs button {
  background: transparent;
  color: rgba(255, 255, 255, 0.65);
  border-color: transparent;
  padding: 6px 14px;
}
.pdp-tabs button.active {
  background: var(--lime);
  color: #091130;
  border-color: var(--lime);
}
.pdp-attr-cols {
  display: grid;
  grid-template-columns: repeat(3, 1fr);
  gap: 20px;
}
.pdp-attr-col {
  display: flex;
  flex-direction: column;
  gap: 16px;
}
.pdp-grp-title {
  font: 800 11px/1 var(--font-mono);
  color: var(--lime);
  letter-spacing: 0.08em;
  text-transform: uppercase;
  padding-bottom: 6px;
  border-bottom: 1px solid rgba(255, 255, 255, 0.14);
}
.pdp-stat {
  display: flex;
  justify-content: space-between;
  padding: 4px 0;
  font-size: 13px;
}
.pdp-levels {
  display: grid;
  grid-template-columns: repeat(3, 1fr);
  gap: 12px;
}
.pdp-level-card {
  border: 1.5px solid rgba(195, 250, 71, 0.45);
  background: rgba(255, 255, 255, 0.05);
  border-radius: 8px;
  padding: 14px;
}
.pdp-kv {
  border: 1px solid rgba(255, 255, 255, 0.14);
  background: rgba(255, 255, 255, 0.04);
  border-radius: 8px;
  padding: 10px 12px;
  display: flex;
  flex-direction: column;
  gap: 4px;
}
.pdp-kv span {
  font: 700 10px/1 var(--font-mono);
  color: rgba(194, 178, 255, 0.85);
}
@media (max-width: 900px) {
  .pdp-shell {
    grid-template-columns: 1fr;
  }
  .pdp-attr-cols {
    grid-template-columns: 1fr 1fr;
  }
}
</style>
