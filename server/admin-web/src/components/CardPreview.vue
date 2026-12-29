<script setup lang="ts">
import { ref, computed, watch, onUnmounted } from "vue";
import { useAppStore } from "../app/store";
import {
  type OvrSafe,
  SAFE_PRESETS,
  seriesBadgeClass,
} from "../app/series";
import { Move, Eye, Grid2x2, CheckCircle2, AlertTriangle } from "lucide-vue-next";

const props = withDefaults(
  defineProps<{
    assetId?: string;
    series?: string;
    ovr?: number | string | null;
    pos?: string;
    name?: string;
    ink?: "white" | "black";
    showPos?: boolean;
    effect?: string;
    ovrSafe?: OvrSafe;
    width?: number;
    editable?: boolean;
    showControls?: boolean;
    showSafeBox?: boolean;
    ovrKind?: string;
    allowMatrix?: boolean;
  }>(),
  {
    series: "普通",
    ink: "white",
    showPos: false,
    effect: "none",
    width: 280,
    editable: false,
    showControls: false,
    showSafeBox: false,
    ovrKind: "base_ovr",
    allowMatrix: true,
  },
);

const emit = defineEmits<{
  (e: "update:ovrSafe", val: OvrSafe): void;
  (e: "update:ink", val: "white" | "black"): void;
  (e: "update:showPos", val: boolean): void;
  (e: "update:effect", val: string): void;
}>();

const store = useAppStore();
const imgUrl = ref("");
const sampleScore = ref<string>("actual");
const matrixOpen = ref(false);
const guideOn = ref(props.showSafeBox);
const contrastRatio = ref<number | null>(null);
const stageRef = ref<HTMLElement | null>(null);

const safe = computed<OvrSafe>(() => {
  if (props.ovrSafe && props.ovrSafe.r > props.ovrSafe.l && props.ovrSafe.b > props.ovrSafe.t) {
    return props.ovrSafe;
  }
  return props.series === "普通" ? SAFE_PRESETS.league : SAFE_PRESETS.doc29;
});

const displayOvr = computed(() => {
  if (sampleScore.value !== "actual") return sampleScore.value;
  if (props.ovr === null || props.ovr === undefined || props.ovr === "") return "—";
  return String(props.ovr);
});

const effectClass = computed(() => {
  if (!props.effect || props.effect === "none") return "";
  return `fx-${props.effect}`;
});

const safeStyle = computed(() => ({
  left: `${safe.value.l * 100}%`,
  top: `${safe.value.t * 100}%`,
  width: `${(safe.value.r - safe.value.l) * 100}%`,
  height: `${(safe.value.b - safe.value.t) * 100}%`,
}));

const ovrFontPx = computed(() => {
  const sw = props.width * (safe.value.r - safe.value.l);
  const sh = (props.width * 4) / 3 * (safe.value.b - safe.value.t);
  return Math.max(10, Math.min(sw * 0.72, sh * 0.56));
});

const posFontPx = computed(() => {
  const sh = (props.width * 4) / 3 * (safe.value.b - safe.value.t);
  return Math.max(8, Math.min(ovrFontPx.value * 0.42, sh * 0.24));
});

const hidePosDueToWidth = computed(() => props.width < 120);

watch(
  () => [props.assetId, props.width],
  async ([id, w]) => {
    if (!id) {
      imgUrl.value = "";
      contrastRatio.value = null;
      return;
    }
    const tier = Number(w) <= 180 ? 180 : Number(w) <= 360 ? 360 : Number(w) <= 720 ? 720 : 1440;
    imgUrl.value = await store.loadImage(String(id), tier);
  },
  { immediate: true },
);

function relLum(r: number, g: number, b: number) {
  const c = [r, g, b].map((v) => {
    const s = v / 255;
    return s <= 0.03928 ? s / 12.92 : Math.pow((s + 0.055) / 1.055, 2.4);
  });
  return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2];
}

function measureContrast() {
  if (!imgUrl.value) {
    contrastRatio.value = null;
    return;
  }
  const img = new Image();
  img.onload = () => {
    try {
      const cw = 120;
      const ch = 160;
      const canvas = document.createElement("canvas");
      canvas.width = cw;
      canvas.height = ch;
      const ctx = canvas.getContext("2d");
      if (!ctx) return;
      ctx.drawImage(img, 0, 0, cw, ch);
      const sx = Math.max(0, Math.floor(safe.value.l * cw));
      const sy = Math.max(0, Math.floor(safe.value.t * ch));
      const sw = Math.max(2, Math.floor((safe.value.r - safe.value.l) * cw));
      const sh = Math.max(2, Math.floor((safe.value.b - safe.value.t) * ch));
      const data = ctx.getImageData(sx, sy, sw, sh).data;
      let total = 0;
      let count = 0;
      for (let i = 0; i < data.length; i += 4) {
        total += relLum(data[i], data[i + 1], data[i + 2]);
        count++;
      }
      const bgLum = count ? total / count : 0.1;
      const fgLum = props.ink === "black" ? 0.01 : 1.0;
      const hi = Math.max(bgLum, fgLum);
      const lo = Math.min(bgLum, fgLum);
      contrastRatio.value = Number(((hi + 0.05) / (lo + 0.05)).toFixed(2));
    } catch {
      contrastRatio.value = null;
    }
  };
  img.src = imgUrl.value;
}

watch(() => [imgUrl.value, props.ink, safe.value.l, safe.value.t, safe.value.r, safe.value.b], measureContrast);

// Drag-to-move / corner-resize ovr_safe box
let dragMode: "" | "move" | "resize" = "";
let startX = 0;
let startY = 0;
let origSafe: OvrSafe = { ...safe.value };

function startDrag(mode: "move" | "resize", e: PointerEvent) {
  if (!props.editable || !stageRef.value) return;
  e.preventDefault();
  e.stopPropagation();
  dragMode = mode;
  startX = e.clientX;
  startY = e.clientY;
  origSafe = { ...safe.value };
  window.addEventListener("pointermove", onDrag);
  window.addEventListener("pointerup", endDrag);
}

function onDrag(e: PointerEvent) {
  if (!dragMode || !stageRef.value) return;
  const rect = stageRef.value.getBoundingClientRect();
  const dx = (e.clientX - startX) / rect.width;
  const dy = (e.clientY - startY) / rect.height;
  const r3 = (n: number) => Math.round(n * 1000) / 1000;
  if (dragMode === "move") {
    const w = origSafe.r - origSafe.l;
    const h = origSafe.b - origSafe.t;
    const l = Math.max(0, Math.min(1 - w, origSafe.l + dx));
    const t = Math.max(0, Math.min(1 - h, origSafe.t + dy));
    emit("update:ovrSafe", { l: r3(l), t: r3(t), r: r3(l + w), b: r3(t + h) });
  } else {
    const r = Math.max(origSafe.l + 0.08, Math.min(1, origSafe.r + dx));
    const b = Math.max(origSafe.t + 0.08, Math.min(1, origSafe.b + dy));
    emit("update:ovrSafe", { l: origSafe.l, t: origSafe.t, r: r3(r), b: r3(b) });
  }
}

function endDrag() {
  dragMode = "";
  window.removeEventListener("pointermove", onDrag);
  window.removeEventListener("pointerup", endDrag);
}

onUnmounted(endDrag);
</script>

<template>
  <div class="cp-wrap" :class="`series-${series}`">
    <div
      ref="stageRef"
      class="cp-stage"
      :class="effectClass"
      :style="{ width: `${width}px` }"
    >
      <img v-if="imgUrl" :src="imgUrl" class="cp-art" draggable="false" />
      <div v-else class="cp-empty">
        <span class="pill" :class="seriesBadgeClass(series)">{{ series }}</span>
        <span class="mono" style="font-size: 11px; opacity: 0.7">{{ assetId ? '本地卡面 · ' + assetId.slice(0,8) : '未绑定卡面' }}</span>
      </div>

      <!-- Dynamic score layer always above effects (z-index: 5 > fx z-index: 2) -->
      <div
        class="cp-safe"
        :class="{ guided: guideOn || editable, draggable: editable }"
        :style="safeStyle"
        @pointerdown="editable && startDrag('move', $event)"
      >
        <div
          class="cp-ovr"
          :style="{
            color: ink === 'black' ? '#0b0e17' : '#ffffff',
            fontSize: `${ovrFontPx}px`,
            textShadow:
              ink === 'black'
                ? '0 1px 2px rgba(255,255,255,0.8)'
                : '0 2px 6px rgba(0,0,0,0.85), 0 0 2px rgba(0,0,0,0.95)',
          }"
        >
          {{ displayOvr }}
        </div>
        <div
          v-if="showPos && pos && !hidePosDueToWidth"
          class="cp-pos"
          :style="{
            color: ink === 'black' ? '#0b0e17' : '#e9ecf8',
            fontSize: `${posFontPx}px`,
            textShadow:
              ink === 'black'
                ? '0 1px 2px rgba(255,255,255,0.8)'
                : '0 1px 4px rgba(0,0,0,0.9)',
          }"
        >
          {{ pos }}
        </div>
        <div
          v-if="editable"
          class="cp-resize"
          title="拖动缩放安全区"
          @pointerdown="startDrag('resize', $event)"
        />
      </div>

      <span
        v-if="contrastRatio !== null && width >= 180 && showControls"
        class="cp-contrast mono"
        :class="contrastRatio >= 4.5 ? 'pass' : 'fail'"
      >
        <CheckCircle2 v-if="contrastRatio >= 4.5" style="width: 11px; height: 11px" />
        <AlertTriangle v-else style="width: 11px; height: 11px" />
        {{ contrastRatio }}:1
      </span>
    </div>

    <div v-if="showControls" class="cp-controls col">
      <div class="row between">
        <div class="row" style="gap: 4px">
          <button
            v-for="s in ['actual', '1', '9', '10', '88', '99']"
            :key="s"
            class="sm"
            :class="{ lime: sampleScore === s }"
            @click="sampleScore = s"
          >
            {{ s === "actual" ? ovrKind === "stage_ovr" ? "关" : "实" : s }}
          </button>
        </div>
        <button class="sm" @click="matrixOpen = true" title="边界矩阵">
          <Grid2x2 style="width: 13px; height: 13px" />矩阵
        </button>
      </div>

      <div class="row" style="gap: 6px">
        <button
          class="sm"
          :class="{ navy: ink === 'white' }"
          @click="emit('update:ink', 'white')"
        >
          浅字
        </button>
        <button
          class="sm"
          :class="{ lime: ink === 'black' }"
          @click="emit('update:ink', 'black')"
        >
          深字
        </button>
        <button
          class="sm"
          :class="{ violet: showPos }"
          @click="emit('update:showPos', !showPos)"
        >
          POS
        </button>
        <button
          class="sm"
          :class="{ lavender: guideOn }"
          @click="guideOn = !guideOn"
        >
          <Eye style="width: 12px; height: 12px" />安全区
        </button>
      </div>

      <div v-if="editable" class="col" style="gap: 6px">
        <div class="row" style="gap: 4px">
          <button class="sm" @click="emit('update:ovrSafe', { ...SAFE_PRESETS.league })">
            <Move style="width: 12px; height: 12px" />联赛预设
          </button>
          <button class="sm" @click="emit('update:ovrSafe', { ...SAFE_PRESETS.doc29 })">
            文档29
          </button>
          <select
            class="sm"
            style="padding: 3px 6px; font-size: 11px"
            :value="effect"
            @change="emit('update:effect', ($event.target as HTMLSelectElement).value)"
          >
            <option value="none">无特效</option>
            <option value="edge-glow">edge-glow</option>
            <option value="shimmer">shimmer</option>
            <option value="holo">holo</option>
          </select>
        </div>
        <div class="mono" style="font-size: 10px; opacity: 0.85">
          L:{{ safe.l.toFixed(3) }} T:{{ safe.t.toFixed(3) }} R:{{ safe.r.toFixed(3) }} B:{{ safe.b.toFixed(3) }}
        </div>
      </div>
    </div>

    <el-dialog v-if="allowMatrix" v-model="matrixOpen" title="边界矩阵 · 1/9/10/88/99 × 120/300/600" width="min(980px, 96vw)">
      <div v-if="matrixOpen" class="cp-matrix">
        <div v-for="w in [120, 300]" :key="w" class="col">
          <span class="kicker">{{ w }}px</span>
          <div class="row" style="align-items: flex-start">
            <CardPreview
              v-for="sc in [1, 9, 10, 88, 99]"
              :key="`${w}-${sc}`"
              :asset-id="assetId"
              :series="series"
              :ovr="sc"
              :pos="pos || 'CMF'"
              :ink="ink"
              :show-pos="showPos"
              :effect="effect"
              :ovr-safe="safe"
              :width="w"
              :show-safe-box="true"
              :allow-matrix="false"
            />
          </div>
        </div>
        <div class="col">
          <span class="kicker">600px · 99 / 1</span>
          <div class="row" style="align-items: flex-start">
            <CardPreview
              :asset-id="assetId"
              :series="series"
              :ovr="99"
              :pos="pos || 'CMF'"
              :ink="ink"
              :show-pos="showPos"
              :effect="effect"
              :ovr-safe="safe"
              :width="420"
              :show-safe-box="true"
              :allow-matrix="false"
            />
          </div>
        </div>
      </div>
    </el-dialog>
  </div>
</template>

<style scoped>
.cp-wrap {
  display: inline-flex;
  flex-direction: column;
  gap: 8px;
  max-width: 100%;
}
.cp-stage {
  position: relative;
  aspect-ratio: 3 / 4;
  border-radius: 10px;
  overflow: hidden;
  background: linear-gradient(155deg, #0b1336, #1a1047);
  border: 2px solid var(--s-edge, var(--navy));
  user-select: none;
}
.cp-art {
  width: 100%;
  height: 100%;
  object-fit: cover;
  display: block;
  position: relative;
  z-index: 1;
}
.cp-empty {
  width: 100%;
  height: 100%;
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  gap: 8px;
  color: #fff;
}
.cp-safe {
  position: absolute;
  z-index: 5;
  display: flex;
  flex-direction: column;
  justify-content: flex-start;
  align-items: flex-start;
  padding: 4% 6%;
  box-sizing: border-box;
}
.cp-safe.guided {
  outline: 1.5px dashed rgba(195, 250, 71, 0.9);
  background: rgba(108, 62, 245, 0.14);
}
.cp-safe.draggable {
  cursor: move;
}
.cp-ovr {
  font-family: var(--font-mono);
  font-weight: 900;
  line-height: 0.92;
  letter-spacing: -0.04em;
  font-variant-numeric: tabular-nums;
}
.cp-pos {
  font-family: var(--font-mono);
  font-weight: 800;
  line-height: 1.1;
  margin-top: 2px;
  letter-spacing: 0.02em;
}
.cp-resize {
  position: absolute;
  right: -3px;
  bottom: -3px;
  width: 10px;
  height: 10px;
  background: var(--lime);
  border: 1.5px solid #091130;
  border-radius: 2px;
  cursor: nwse-resize;
}
.cp-contrast {
  position: absolute;
  right: 6px;
  bottom: 6px;
  z-index: 6;
  display: inline-flex;
  align-items: center;
  gap: 3px;
  padding: 2px 6px;
  border-radius: 999px;
  font-size: 10px;
  font-weight: 700;
}
.cp-contrast.pass {
  background: rgba(22, 101, 52, 0.9);
  color: #dcfce7;
}
.cp-contrast.fail {
  background: rgba(159, 18, 57, 0.92);
  color: #ffe4e8;
}
.cp-controls {
  gap: 6px;
}
.cp-matrix {
  display: flex;
  flex-direction: column;
  gap: 18px;
  background: var(--navy-deep);
  padding: 16px;
  border-radius: 10px;
  color: #fff;
}
</style>
