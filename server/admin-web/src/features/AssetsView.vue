<script setup lang="ts">
import { ref, computed, watch, onMounted } from "vue";
import { useRoute, useRouter } from "vue-router";
import { useAppStore } from "../app/store";
import CardPreview from "../components/CardPreview.vue";
import {
  SERIES_KEYS,
  NON_NORMAL_SERIES,
  EFFECT_OPTIONS,
  SAFE_PRESETS,
  seriesBadgeClass,
  decodeName,
  fmtBytes,
  exportJSON,
  type OvrSafe,
} from "../app/series";
import { ElMessage, ElDrawer } from "element-plus";
import {
  UploadCloud,
  RefreshCw,
  Search,
  ChevronLeft,
  ChevronRight,
  SlidersHorizontal,
  Download,
  HardDrive,
} from "lucide-vue-next";

const store = useAppStore();
const route = useRoute();
const router = useRouter();

const seriesFilter = ref(String(route.query.series || ""));
const folderFilter = ref("");
const purposeFilter = ref("card");
const sourceFilter = ref("");
const q = ref("");
const page = ref(0);
const total = ref(0);
const items = ref<any[]>([]);
const busy = ref(false);
const scanning = ref(false);

// Upload controls
const uploadPurpose = ref("card");
const uploadSeries = ref("Moment");
const uploadProgress = ref("");
const failedFiles = ref<File[]>([]);
const dragOver = ref(false);
const batchFilter = ref("");

// Inspector drawer
const inspectOpen = ref(false);
const inspecting = ref<any>(null);
const inspRefs = ref<any[]>([]);
const inspSafe = ref<OvrSafe>({ ...SAFE_PRESETS.league });
const inspInk = ref<"white" | "black">("white");
const inspShowPos = ref(false);
const inspEffect = ref("none");
const inspSeries = ref("普通");
const inspLayout = ref("");
const inspReason = ref("");

// Series default config drawer
const seriesCfgOpen = ref(false);
const cfgSeries = ref("普通");
const cfgSafe = ref<OvrSafe>({ ...SAFE_PRESETS.league });
const cfgInk = ref<"white" | "black">("white");
const cfgShowPos = ref(false);
const cfgEffect = ref("none");
const cfgLayout = ref("");

// Batch binding drawer
const bindOpen = ref(false);
const bindings = ref<any[]>([]);
const bindPreview = ref<any>(null);
const bindReason = ref("");

const folders = computed(() => Object.keys(store.localCards.folders || {}).sort());

async function fetchAssets() {
  busy.value = true;
  try {
    const params = new URLSearchParams({
      page: String(page.value),
      limit: "24",
    });
    if (purposeFilter.value) params.set("purpose", purposeFilter.value);
    if (seriesFilter.value) params.set("series", seriesFilter.value);
    if (folderFilter.value) params.set("folder", folderFilter.value);
    if (sourceFilter.value) params.set("source_kind", sourceFilter.value);
    if (q.value.trim()) params.set("q", q.value.trim());
    const res = await store.api(`assets?${params.toString()}`);
    items.value = res.items || [];
    total.value = res.total || 0;
    if (res.series_counts) store.data.series_counts = res.series_counts;
    if (res.local_cards) store.data.local_cards = res.local_cards;
    for (const it of items.value) {
      store.loadImage(it.asset_id, it.purpose === "card" ? 180 : 360);
    }
  } catch (e: any) {
    ElMessage.error(e.message);
  } finally {
    busy.value = false;
  }
}

watch(
  [seriesFilter, folderFilter, purposeFilter, sourceFilter],
  () => {
    page.value = 0;
    router.replace({ query: { series: seriesFilter.value || undefined } });
    fetchAssets();
  },
);

let searchTimer: number | undefined;
watch(q, () => {
  clearTimeout(searchTimer);
  searchTimer = window.setTimeout(() => {
    page.value = 0;
    fetchAssets();
  }, 240);
});

onMounted(fetchAssets);

async function rescan() {
  scanning.value = true;
  try {
    const res = await store.api("local-cards/rescan", {});
    store.data.local_cards = res;
    await store.refresh();
    await fetchAssets();
    ElMessage.success(`${res.count.toLocaleString()} 张 · ${res.elapsed_ms}ms`);
  } catch (e: any) {
    ElMessage.error(e.message);
  } finally {
    scanning.value = false;
  }
}

async function handleUpload(files: File[]) {
  if (!files.length) return;
  failedFiles.value = [];
  const batch = crypto.randomUUID().slice(0, 8);
  let done = 0;
  store.busy = true;
  try {
    for (const f of files) {
      uploadProgress.value = `${++done}/${files.length}`;
      try {
        await store.uploadFile(f, {
          purpose: uploadPurpose.value,
          series: uploadPurpose.value === "card" ? uploadSeries.value : "",
          batch,
        });
      } catch (e: any) {
        failedFiles.value.push(f);
        ElMessage.error(`${f.name}: ${e.message}`);
      }
    }
    await store.refresh();
    await fetchAssets();
  } finally {
    store.busy = false;
    uploadProgress.value = "";
  }
}

function onDrop(e: DragEvent) {
  dragOver.value = false;
  const files = Array.from(e.dataTransfer?.files || []);
  handleUpload(files);
}

async function openInspect(it: any) {
  inspecting.value = it;
  const m = it.series_meta || store.effectiveSeriesMeta(it.series);
  inspSafe.value = { ...(it.ovr_safe || m.ovr_safe) };
  inspInk.value = m.ink || "white";
  inspShowPos.value = !!m.show_pos;
  inspEffect.value = m.effect || "none";
  inspSeries.value = it.series || "普通";
  inspLayout.value = it.layout_key || m.layout_key || "";
  inspReason.value = "";
  inspectOpen.value = true;
  if (store.can("content.read")) {
    try {
      inspRefs.value = (await store.api(`assets/${it.asset_id}/references`)) || [];
    } catch {
      inspRefs.value = [];
    }
  }
}

async function saveAssetMeta() {
  if (!inspecting.value) return;
  try {
    await store.api(`assets/${inspecting.value.asset_id}/meta`, {
      series: inspecting.value.source_kind === "local_index" ? "普通" : inspSeries.value,
      art_mode: "FULL_ART",
      layout_key: inspLayout.value,
      ovr_safe: inspSafe.value,
      series_meta: {
        art_mode: "FULL_ART",
        layout_key: inspLayout.value,
        ovr_safe: inspSafe.value,
        show_pos: inspShowPos.value,
        ink: inspInk.value,
        effect: inspEffect.value,
      },
      reason: inspReason.value || "更新安全区与特效",
    });
    await store.refresh();
    await fetchAssets();
    ElMessage.success("元数据已保存");
    inspectOpen.value = false;
  } catch (e: any) {
    ElMessage.error(e.message);
  }
}

function openSeriesCfg(s: string) {
  cfgSeries.value = s;
  const m = store.effectiveSeriesMeta(s);
  cfgSafe.value = { ...m.ovr_safe };
  cfgInk.value = m.ink || "white";
  cfgShowPos.value = !!m.show_pos;
  cfgEffect.value = m.effect || "none";
  cfgLayout.value = m.layout_key || "";
  seriesCfgOpen.value = true;
}

async function saveSeriesCfg() {
  try {
    await store.api(`series/${encodeURIComponent(cfgSeries.value)}`, {
      meta: {
        art_mode: "FULL_ART",
        layout_key: cfgLayout.value,
        ovr_safe: cfgSafe.value,
        show_pos: cfgShowPos.value,
        ink: cfgInk.value,
        effect: cfgEffect.value,
      },
      reason: `更新 ${cfgSeries.value} 系列默认配置`,
    });
    await store.refresh();
    await fetchAssets();
    ElMessage.success(`${cfgSeries.value} 默认值已更新`);
    seriesCfgOpen.value = false;
  } catch (e: any) {
    ElMessage.error(e.message);
  }
}

async function retryJob(jobId: string) {
  try {
    await store.api(`uploads/${jobId}/retry`, {});
    await store.trackUpload(jobId);
    await store.refresh();
    await fetchAssets();
  } catch (e: any) {
    ElMessage.error(e.message);
  }
}

async function runBind(commit: boolean) {
  try {
    const res = await store.api(`imports/${commit ? "bind" : "bind-preview"}`, {
      Rows: bindings.value,
      Digest: bindPreview.value?.digest,
      Reason: bindReason.value,
    });
    if (!commit) bindPreview.value = res;
    else {
      bindings.value = [];
      bindPreview.value = null;
      bindReason.value = "";
      bindOpen.value = false;
      await store.refresh();
      ElMessage.success("绑定完成");
    }
  } catch (e: any) {
    ElMessage.error(e.message);
  }
}
</script>

<template>
  <div class="col" style="gap: 14px">
    <div class="row between">
      <div>
        <div class="kicker">YF / ASSETS</div>
        <h1 class="page-h1">素材库</h1>
      </div>
      <div class="row">
        <span class="pill navy mono">
          <HardDrive style="width: 12px; height: 12px" />
          {{ (store.localCards.count || 0).toLocaleString() }} · {{ fmtBytes(store.localCards.bytes) }}
        </span>
        <button v-if="store.can('asset.write')" :disabled="scanning" @click="rescan">
          <RefreshCw :class="{ spin: scanning }" />重扫普通卡
        </button>
        <button
          v-if="store.can('asset.write') && store.can('player.commit')"
          @click="bindOpen = true"
        >
          批量绑定
        </button>
      </div>
    </div>

    <!-- 7-Series Reserved Slot Strip -->
    <div class="slot-grid">
      <div
        v-for="s in SERIES_KEYS"
        :key="s"
        class="slot-card"
        :class="[`series-${s}`, { active: seriesFilter === s && purposeFilter === 'card' }]"
        @click="purposeFilter = 'card'; seriesFilter = seriesFilter === s ? '' : s; if (s !== '普通') folderFilter = ''"
      >
        <div class="row between" style="width: 100%">
          <span class="pill" :class="seriesBadgeClass(s)" style="font-size: 10px">{{ s }}</span>
          <button
            v-if="store.can('asset.write')"
            class="sm icon ghost"
            style="width: 24px; height: 24px"
            title="系列默认参数"
            @click.stop="openSeriesCfg(s)"
          >
            <SlidersHorizontal style="width: 12px; height: 12px" />
          </button>
        </div>
        <div class="mono" style="font-size: 22px; font-weight: 900; color: var(--navy)">
          {{ (store.seriesCounts[s] || 0).toLocaleString() }}
        </div>
        <div class="row between" style="width: 100%">
          <span class="mono" style="font-size: 9px; color: var(--muted)">
            {{ ["Time", "History", "Glory", "King"].includes(s) ? "HISTORY" : "ACTIVE" }}
          </span>
          <span class="mono" style="font-size: 9px; font-weight: 700; color: var(--violet)">
            {{ s === "普通" ? "INDEX" : (store.seriesCounts[s] ? "READY" : "RESERVED") }}
          </span>
        </div>
      </div>
    </div>

    <!-- Upload Dropzone -->
    <div
      v-if="store.can('asset.write')"
      class="panel upload-zone"
      :class="{ over: dragOver }"
      @dragover.prevent="dragOver = true"
      @dragleave="dragOver = false"
      @drop.prevent="onDrop"
    >
      <div class="row between">
        <div class="row">
          <UploadCloud style="color: var(--violet); width: 22px; height: 22px" />
          <select v-model="uploadPurpose">
            <option value="card">竖卡 3:4</option>
            <option value="banner">横幅 16:9</option>
            <option value="event">封面 16:9</option>
            <option value="badge">队徽 1:1</option>
            <option value="portrait">肖像 1:1</option>
          </select>
          <select v-if="uploadPurpose === 'card'" v-model="uploadSeries">
            <option v-for="s in NON_NORMAL_SERIES" :key="s" :value="s">{{ s }}</option>
          </select>
          <label class="upload-btn">
            选择文件
            <input
              type="file"
              multiple
              accept="image/png,image/jpeg,image/webp"
              hidden
              @change="handleUpload(Array.from(($event.target as HTMLInputElement).files || []))"
            />
          </label>
          <span v-if="uploadProgress" class="pill lime mono">{{ uploadProgress }}</span>
          <button v-if="failedFiles.length" class="sm danger" @click="handleUpload(failedFiles)">
            重试 {{ failedFiles.length }}
          </button>
        </div>
        <span class="mono" style="font-size: 11px; color: var(--muted)">PNG / JPEG / WebP · ≤16MB</span>
      </div>
    </div>

    <!-- Filters -->
    <div class="row between">
      <div class="row" style="flex: 1">
        <div class="row nowrap" style="position: relative; min-width: 240px; flex: 1; max-width: 360px">
          <Search style="position: absolute; left: 9px; opacity: 0.55" />
          <input v-model="q" style="width: 100%; padding-left: 32px" placeholder="姓名 / 路径 / 俱乐部 / ID" />
        </div>
        <select v-model="purposeFilter">
          <option value="card">卡面</option>
          <option value="banner">横幅</option>
          <option value="event">封面</option>
          <option value="badge">队徽</option>
          <option value="portrait">肖像</option>
          <option value="">全部用途</option>
        </select>
        <select v-model="sourceFilter">
          <option value="">全部来源</option>
          <option value="local_index">本地索引</option>
          <option value="admin_upload">管理员上传</option>
        </select>
        <select v-if="purposeFilter === 'card' && (seriesFilter === '' || seriesFilter === '普通')" v-model="folderFilter">
          <option value="">全部目录</option>
          <option v-for="f in folders" :key="f" :value="f">
            {{ f }} ({{ store.localCards.folders[f] }})
          </option>
        </select>
      </div>
      <span class="mono" style="font-size: 12px; color: var(--muted)">{{ total.toLocaleString() }} 项</span>
    </div>

    <!-- Gallery Grid -->
    <div class="gallery-grid" v-loading="busy">
      <button
        v-for="it in items"
        :key="it.asset_id"
        class="gal-card"
        :class="`series-${it.series || '普通'}`"
        @click="openInspect(it)"
      >
        <div class="gal-thumb" :class="it.purpose !== 'card' ? 'wide' : ''">
          <img v-if="store.getImage(it.asset_id, it.purpose === 'card' ? 180 : 360)" :src="store.getImage(it.asset_id, it.purpose === 'card' ? 180 : 360)" />
          <span v-else class="mono" style="font-size: 10px; color: #fff; opacity: 0.6">WEBP…</span>
          <span
            v-if="it.source_kind === 'admin_upload'"
            class="gal-tag pill lime mono"
          >UP</span>
        </div>
        <div class="gal-meta">
          <div class="gal-name">{{ decodeName(it.name) }}</div>
          <div class="row between" style="gap: 4px">
            <span class="pill" :class="seriesBadgeClass(it.series)" style="font-size: 9px; padding: 1px 5px">
              {{ it.folder || it.series || it.purpose }}
            </span>
            <span class="mono" style="font-size: 10px; color: var(--muted)">
              {{ it.ref_count ? `R${it.ref_count}` : fmtBytes(it.bytes) }}
            </span>
          </div>
          <div v-if="it.club_hint" class="mono" style="font-size: 10px; color: var(--violet); overflow: hidden; text-overflow: ellipsis; white-space: nowrap">
            {{ it.club_hint }}
          </div>
        </div>
      </button>
      <div v-if="!items.length && !busy" class="gal-empty panel">
        <span class="pill" :class="seriesBadgeClass(seriesFilter)">{{ seriesFilter || "EMPTY" }}</span>
        <span class="mono" style="font-size: 12px; color: var(--muted)">
          {{ seriesFilter && seriesFilter !== "普通" ? "预留槽位 · 待上传" : "无匹配结果" }}
        </span>
      </div>
    </div>

    <div class="row between" v-if="total > 24">
      <button class="sm" :disabled="page === 0" @click="page--; fetchAssets()"><ChevronLeft />上一页</button>
      <span class="mono" style="font-size: 12px">{{ page + 1 }} / {{ Math.ceil(total / 24) }}</span>
      <button class="sm" :disabled="(page + 1) * 24 >= total" @click="page++; fetchAssets()">下一页<ChevronRight /></button>
    </div>

    <!-- Upload Jobs Queue -->
    <details v-if="store.can('asset.write') && store.jobs.length" class="panel">
      <summary class="mono" style="cursor: pointer; font-weight: 700">
        上传队列 · {{ store.jobs.length }}
      </summary>
      <div class="row between" style="margin: 10px 0">
        <input v-model="batchFilter" placeholder="批号 / 文件名" style="width: 240px" />
        <button class="sm" @click="exportJSON('failed-uploads.json', store.jobs.filter((j) => j.Status === 'FAILED'))">
          <Download />失败清单
        </button>
      </div>
      <div class="table-wrap" style="box-shadow: none">
        <table class="table">
          <thead>
            <tr><th>Batch</th><th>File</th><th>Series</th><th>Status</th><th></th></tr>
          </thead>
          <tbody>
            <tr v-for="j in store.jobs.filter((x) => (x.Batch + x.Name).includes(batchFilter))" :key="j.ID">
              <td class="mono">{{ j.Batch }}</td>
              <td>{{ j.Name }}</td>
              <td><span class="pill" :class="seriesBadgeClass(j.Series)">{{ j.Series || j.Purpose }}</span></td>
              <td>
                <span class="pill" :class="j.Status === 'READY' ? 'ok' : j.Status === 'FAILED' ? 'danger' : 'lavender'">
                  {{ j.Status }}
                </span>
                <span v-if="j.Error" class="mono" style="font-size: 11px; color: var(--danger); margin-left: 6px">{{ j.Error }}</span>
              </td>
              <td><button v-if="j.Status === 'FAILED'" class="sm" @click="retryJob(j.ID)">重试</button></td>
            </tr>
          </tbody>
        </table>
      </div>
    </details>

    <!-- Card Inspector Drawer -->
    <el-drawer v-model="inspectOpen" :title="inspecting ? decodeName(inspecting.name) : ''" size="min(480px, 100vw)">
      <div v-if="inspecting" class="col" style="gap: 14px">
        <div class="panel dark" style="display: flex; justify-content: center; padding: 18px">
          <CardPreview
            v-if="inspecting.purpose === 'card'"
            :asset-id="inspecting.asset_id"
            :series="inspSeries"
            :ovr="88"
            pos="CMF"
            :ink="inspInk"
            :show-pos="inspShowPos"
            :effect="inspEffect"
            :ovr-safe="inspSafe"
            :width="280"
            :editable="store.can('asset.write')"
            :show-controls="true"
            :show-safe-box="true"
            @update:ovr-safe="inspSafe = $event"
            @update:ink="inspInk = $event"
            @update:show-pos="inspShowPos = $event"
            @update:effect="inspEffect = $event"
          />
          <img
            v-else
            :src="store.getImage(inspecting.asset_id, 720) || store.getImage(inspecting.asset_id, 360)"
            style="max-width: 100%; border-radius: 8px"
          />
        </div>

        <div class="field-grid" style="grid-template-columns: 1fr 1fr">
          <div class="mono" style="font-size: 11px; grid-column: 1 / -1; color: var(--muted)">
            ID: {{ inspecting.asset_id }}
            <div v-if="inspecting.rel_path">PATH: {{ inspecting.rel_path }}</div>
          </div>
          <label v-if="inspecting.purpose === 'card' && inspecting.source_kind !== 'local_index'" class="field">
            <span>系列</span>
            <select v-model="inspSeries">
              <option v-for="s in NON_NORMAL_SERIES" :key="s" :value="s">{{ s }}</option>
            </select>
          </label>
          <label
            v-if="inspecting.purpose === 'card'"
            class="field"
            :style="inspecting.source_kind === 'local_index' ? 'grid-column: 1 / -1' : ''"
          >
            <span>layout_key</span>
            <input class="mono" v-model="inspLayout" />
          </label>
          <label v-if="inspecting.purpose === 'card'" class="field" style="grid-column: 1 / -1">
            <span>原因</span>
            <input v-model="inspReason" placeholder="校准 / 特效变更" />
          </label>
        </div>

        <button
          v-if="inspecting.purpose === 'card' && store.can('asset.write')"
          class="lime"
          @click="saveAssetMeta"
        >
          保存校准与特效
        </button>

        <div v-if="inspRefs.length" class="col" style="gap: 6px">
          <span class="kicker">REFERENCES · {{ inspRefs.length }}</span>
          <div v-for="r in inspRefs" :key="`${r.ID}-${r.Revision}`" class="row between mono" style="font-size: 12px">
            <span>{{ r.Name }}</span>
            <span class="pill muted">V{{ r.Revision }}</span>
          </div>
        </div>
      </div>
    </el-drawer>

    <!-- Series Default Config Drawer -->
    <el-drawer v-model="seriesCfgOpen" :title="`系列默认 · ${cfgSeries}`" size="min(440px, 100vw)">
      <div class="col" style="gap: 12px">
        <div class="panel dark" style="display: flex; justify-content: center">
          <CardPreview
            :series="cfgSeries"
            :ovr="92"
            pos="CF"
            :ink="cfgInk"
            :show-pos="cfgShowPos"
            :effect="cfgEffect"
            :ovr-safe="cfgSafe"
            :width="240"
            :editable="true"
            :show-controls="true"
            :show-safe-box="true"
            @update:ovr-safe="cfgSafe = $event"
            @update:ink="cfgInk = $event"
            @update:show-pos="cfgShowPos = $event"
            @update:effect="cfgEffect = $event"
          />
        </div>
        <label class="field">
          <span>layout_key</span>
          <input class="mono" v-model="cfgLayout" />
        </label>
        <label class="field">
          <span>effect</span>
          <select v-model="cfgEffect">
            <option v-for="ef in EFFECT_OPTIONS" :key="ef" :value="ef">{{ ef }}</option>
          </select>
        </label>
        <button class="navy" @click="saveSeriesCfg">保存系列默认</button>
      </div>
    </el-drawer>

    <!-- Batch Binding Drawer -->
    <el-drawer v-model="bindOpen" title="批量绑定卡面" size="min(560px, 100vw)">
      <div class="col" style="gap: 10px">
        <button class="sm" @click="bindings.push({ ID: '', Version: 1, Asset: '' })">＋ 新增行</button>
        <div v-for="(row, n) in bindings" :key="n" class="row nowrap">
          <select
            v-model="row.ID"
            style="flex: 1"
            @change="row.Version = store.data.items[row.ID]?.Versions?.length || 1"
          >
            <option value="">选卡</option>
            <option v-for="c in store.cards" :key="c.ID" :value="c.ID">
              {{ c.Versions.at(-1).Name }} · {{ c.Versions.at(-1).Code }} V{{ c.Versions.length }}
            </option>
          </select>
          <input v-model="row.Asset" class="mono" placeholder="asset_id (64-hex)" style="flex: 1" />
          <button class="sm danger" @click="bindings.splice(n, 1)">×</button>
        </div>
        <button class="lime" :disabled="!bindings.length" @click="runBind(false)">核对差异</button>
        <template v-if="bindPreview">
          <pre class="mono" style="background: var(--navy-deep); color: #e2e8f0; padding: 10px; border-radius: 8px; overflow: auto; font-size: 11px">{{ JSON.stringify(bindPreview.diff, null, 2) }}</pre>
          <input v-model="bindReason" placeholder="绑定原因" />
          <button class="navy" :disabled="!bindReason.trim()" @click="runBind(true)">确认生成修订</button>
        </template>
      </div>
    </el-drawer>
  </div>
</template>

<style scoped>
.page-h1 {
  margin: 4px 0 0;
  font-size: 32px;
  color: var(--navy);
  letter-spacing: -0.03em;
}
.slot-grid {
  display: grid;
  grid-template-columns: repeat(7, minmax(120px, 1fr));
  gap: 10px;
  overflow-x: auto;
  padding-bottom: 4px;
}
.slot-card {
  border: 2px solid var(--s-accent, var(--border));
  background: var(--surface);
  border-radius: 10px;
  padding: 10px 12px;
  cursor: pointer;
  display: flex;
  flex-direction: column;
  gap: 6px;
  box-shadow: 3px 3px 0 var(--s-edge, var(--navy));
  transition: transform 0.12s;
}
.slot-card:hover {
  transform: translate(-1px, -1px);
}
.slot-card.active {
  background: var(--violet-soft);
  border-color: var(--violet);
  box-shadow: 3px 3px 0 var(--navy);
}
.upload-zone {
  border-style: dashed;
  border-color: var(--violet);
  background: linear-gradient(90deg, #faf8ff, #f5f9ff);
}
.upload-zone.over {
  background: var(--lime);
  border-style: solid;
}
.upload-btn {
  display: inline-flex;
  align-items: center;
  padding: 7px 14px;
  background: var(--lime);
  border: 2px solid var(--border);
  border-radius: 7px;
  font-weight: 700;
  cursor: pointer;
}
.gallery-grid {
  display: grid;
  grid-template-columns: repeat(auto-fill, minmax(162px, 1fr));
  gap: 12px;
}
.gal-card {
  display: flex;
  flex-direction: column;
  align-items: stretch;
  padding: 8px;
  gap: 8px;
  text-align: left;
  border-color: var(--s-accent, var(--border));
  box-shadow: 3px 3px 0 var(--s-edge, var(--navy));
  white-space: normal;
}
.gal-thumb {
  position: relative;
  width: 100%;
  aspect-ratio: 3 / 4;
  border-radius: 6px;
  background: var(--navy-deep);
  overflow: hidden;
  display: flex;
  align-items: center;
  justify-content: center;
}
.gal-thumb.wide {
  aspect-ratio: 16 / 9;
}
.gal-thumb img {
  width: 100%;
  height: 100%;
  object-fit: cover;
}
.gal-tag {
  position: absolute;
  top: 5px;
  right: 5px;
  font-size: 9px;
  padding: 1px 5px;
}
.gal-meta {
  display: flex;
  flex-direction: column;
  gap: 4px;
}
.gal-name {
  font-size: 12px;
  font-weight: 800;
  overflow: hidden;
  text-overflow: ellipsis;
  white-space: nowrap;
}
.gal-empty {
  grid-column: 1 / -1;
  padding: 48px;
  display: flex;
  flex-direction: column;
  align-items: center;
  gap: 8px;
}
@keyframes spin {
  to { transform: rotate(360deg); }
}
.spin {
  animation: spin 1s linear infinite;
}
</style>
