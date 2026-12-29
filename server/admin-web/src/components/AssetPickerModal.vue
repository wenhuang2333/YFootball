<script setup lang="ts">
import { ref, watch } from "vue";
import { useAppStore } from "../app/store";
import { SERIES_KEYS, seriesBadgeClass, decodeName, fmtBytes } from "../app/series";
import { Search, ChevronLeft, ChevronRight, FolderOpen } from "lucide-vue-next";

const props = withDefaults(
  defineProps<{
    modelValue: boolean;
    purpose?: string;
    defaultSeries?: string;
    allowNormal?: boolean;
  }>(),
  { purpose: "card", defaultSeries: "", allowNormal: true },
);

const emit = defineEmits<{
  (e: "update:modelValue", v: boolean): void;
  (e: "select", asset: any): void;
}>();

const store = useAppStore();
const q = ref("");
const series = ref(props.defaultSeries);
const folder = ref("");
const page = ref(0);
const total = ref(0);
const items = ref<any[]>([]);
const busy = ref(false);

const folderList = () => Object.keys(store.localCards.folders || {}).sort();

async function fetchList() {
  busy.value = true;
  try {
    const params = new URLSearchParams({
      purpose: props.purpose,
      page: String(page.value),
      limit: "24",
    });
    if (series.value) params.set("series", series.value);
    if (folder.value) params.set("folder", folder.value);
    if (q.value.trim()) params.set("q", q.value.trim());
    const res = await store.api(`assets?${params.toString()}`);
    items.value = res.items || [];
    total.value = res.total || 0;
    for (const it of items.value) {
      if (props.purpose !== "card") store.loadImage(it.asset_id, 360);
    }
  } finally {
    busy.value = false;
  }
}

watch(
  () => props.modelValue,
  (open) => {
    if (open) {
      series.value = props.defaultSeries;
      page.value = 0;
      fetchList();
    }
  },
);

let timer: number | undefined;
watch(q, () => {
  clearTimeout(timer);
  timer = window.setTimeout(() => {
    page.value = 0;
    fetchList();
  }, 220);
});

watch([series, folder], () => {
  page.value = 0;
  fetchList();
});

function pick(it: any) {
  emit("select", it);
  emit("update:modelValue", false);
}
</script>

<template>
  <el-dialog
    :model-value="modelValue"
    @update:model-value="emit('update:modelValue', $event)"
    :title="`选择素材 · ${purpose.toUpperCase()}`"
    width="min(1040px, 95vw)"
  >
    <div class="col">
      <div class="row between">
        <div class="row" style="flex: 1; min-width: 240px">
          <div class="row nowrap" style="position: relative; flex: 1; max-width: 360px">
            <Search style="position: absolute; left: 9px; opacity: 0.55" />
            <input
              v-model="q"
              style="width: 100%; padding-left: 32px"
              placeholder="姓名 / 路径 / 俱乐部 / ID"
            />
          </div>
          <select v-if="purpose === 'card' && (series === '' || series === '普通')" v-model="folder">
            <option value="">全部目录</option>
            <option v-for="f in folderList()" :key="f" :value="f">
              {{ f }} ({{ store.localCards.folders[f] }})
            </option>
          </select>
        </div>
        <span class="mono" style="font-size: 12px; color: var(--muted)">
          {{ total.toLocaleString() }} 项
        </span>
      </div>

      <div v-if="purpose === 'card'" class="tabs-bar">
        <button class="tab-chip" :class="{ active: series === '' }" @click="series = ''">全部</button>
        <button
          v-for="s in SERIES_KEYS.filter((k) => allowNormal || k !== '普通')"
          :key="s"
          class="tab-chip"
          :class="{ active: series === s }"
          @click="series = s; if (s !== '普通') folder = ''"
        >
          {{ s }}
          <span class="cnt">{{ store.seriesCounts[s] || 0 }}</span>
        </button>
      </div>

      <div class="picker-grid" v-loading="busy">
        <button
          v-for="it in items"
          :key="it.asset_id"
          class="picker-card"
          :class="`series-${it.series || '普通'}`"
          @click="pick(it)"
        >
          <div class="picker-thumb">
            <img v-if="store.getImage(it.asset_id, purpose === 'card' ? 180 : 360)" :src="store.getImage(it.asset_id, purpose === 'card' ? 180 : 360)" />
            <span v-else class="mono" style="font-size: 10px; opacity: 0.6">{{ purpose === 'card' ? it.asset_id.slice(0,10) : '…' }}</span>
          </div>
          <div class="picker-meta">
            <div class="picker-name">{{ decodeName(it.name) }}</div>
            <div class="row between" style="gap: 4px">
              <span class="pill" :class="seriesBadgeClass(it.series)" style="font-size: 9px; padding: 1px 5px">
                {{ it.folder || it.series || it.purpose }}
              </span>
              <span class="mono" style="font-size: 10px; color: var(--muted)">{{ fmtBytes(it.bytes) }}</span>
            </div>
          </div>
        </button>
        <div v-if="!items.length && !busy" class="picker-empty">
          <FolderOpen />
          <span class="mono">无匹配素材</span>
        </div>
      </div>

      <div class="row between" v-if="total > 24">
        <button class="sm" :disabled="page === 0" @click="page--; fetchList()">
          <ChevronLeft />上一页
        </button>
        <span class="mono" style="font-size: 12px">{{ page + 1 }} / {{ Math.ceil(total / 24) }}</span>
        <button class="sm" :disabled="(page + 1) * 24 >= total" @click="page++; fetchList()">
          下一页<ChevronRight />
        </button>
      </div>
    </div>
  </el-dialog>
</template>

<style scoped>
.picker-grid {
  display: grid;
  grid-template-columns: repeat(auto-fill, minmax(136px, 1fr));
  gap: 10px;
  max-height: 58vh;
  overflow-y: auto;
  padding: 2px;
}
.picker-card {
  display: flex;
  flex-direction: column;
  align-items: stretch;
  padding: 6px;
  text-align: left;
  border-color: var(--s-accent, var(--border));
  gap: 6px;
  white-space: normal;
}
.picker-thumb {
  width: 100%;
  aspect-ratio: 3 / 4;
  background: var(--navy-deep);
  border-radius: 6px;
  overflow: hidden;
  display: flex;
  align-items: center;
  justify-content: center;
  color: #fff;
}
.picker-thumb img {
  width: 100%;
  height: 100%;
  object-fit: cover;
}
.picker-meta {
  display: flex;
  flex-direction: column;
  gap: 4px;
}
.picker-name {
  font-size: 12px;
  font-weight: 700;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}
.picker-empty {
  grid-column: 1 / -1;
  padding: 40px;
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 8px;
  color: var(--muted);
}
</style>
