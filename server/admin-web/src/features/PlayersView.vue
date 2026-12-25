<script setup lang="ts">
import { ref, computed, watch } from "vue";
import { useRouter, useRoute } from "vue-router";
import { useAppStore } from "../app/store";
import {
  SERIES_KEYS,
  seriesBadgeClass,
  itemStatus,
  statusPillClass,
  exportJSON,
} from "../app/series";
import { ElMessage, ElMessageBox, ElDrawer } from "element-plus";
import { Plus, Search, Upload, Download, ChevronLeft, ChevronRight } from "lucide-vue-next";

const store = useAppStore();
const router = useRouter();
const route = useRoute();

const q = ref(String(route.query.q || ""));
const series = ref(String(route.query.series || ""));
const stars = ref(String(route.query.stars || ""));
const pos = ref(String(route.query.pos || ""));
const origin = ref(String(route.query.origin || ""));
const status = ref(String(route.query.status || ""));
const page = ref(Math.max(0, Number(route.query.page) || 0));

const importOpen = ref(false);
const importRows = ref<any[]>([]);
const importReport = ref<any>(null);
const importReason = ref("");

const players = computed(() =>
  store.rows
    .filter((i: any) => i.Kind === "players")
    .filter((i: any) => {
      const v = i.Draft || i.Versions?.at(-1) || {};
      if (series.value && v.Series !== series.value) return false;
      if (stars.value && Number(v.Stars) !== Number(stars.value)) return false;
      if (pos.value && v.Pos !== pos.value) return false;
      if (origin.value && !!v.History !== (origin.value === "历史")) return false;
      if (status.value) {
        const st = itemStatus(i, store.now);
        if (status.value === "草稿" ? !i.Draft : st !== status.value) return false;
      }
      if (q.value) {
        const hay = `${v.Name || ""} ${v.Code || ""} ${v.Series || ""} ${v.Club || ""} ${i.ID}`.toLowerCase();
        if (!hay.includes(q.value.toLowerCase())) return false;
      }
      return true;
    })
    .sort((a: any, b: any) => a.ID.localeCompare(b.ID)),
);

const shown = computed(() => players.value.slice(page.value * 24, page.value * 24 + 24));

watch([q, series, stars, pos, origin, status], () => {
  page.value = 0;
  router.replace({
    query: {
      q: q.value || undefined,
      series: series.value || undefined,
      stars: stars.value || undefined,
      pos: pos.value || undefined,
      origin: origin.value || undefined,
      status: status.value || undefined,
    },
  });
});

watch(
  shown,
  (list) => {
    for (const i of list) {
      const asset = (i.Draft || i.Versions?.at(-1))?.Asset;
      if (asset) store.loadImage(asset, 180);
    }
  },
  { immediate: true },
);

async function showRefs(i: any) {
  try {
    const refs = (await store.api(`players/${i.ID}/references`)) || [];
    await ElMessageBox.alert(refs.length ? refs.join("、") : "无有效引用", "引用");
  } catch (e: any) {
    ElMessage.error(e.message);
  }
}

async function disableCard(i: any) {
  try {
    const refs = (await store.api(`players/${i.ID}/references`)) || [];
    if (refs.length) {
      ElMessage.error(`请先暂停/结束: ${refs.join("、")}`);
      return;
    }
    const { value } = await ElMessageBox.prompt("填写停用原因", i.Versions.at(-1).Name);
    await store.api(`players/${i.ID}/disable`, { Reason: value }, i.Control);
    await store.refresh();
    ElMessage.success("已停用");
  } catch (e: any) {
    if (e instanceof Error && e.message) ElMessage.error(e.message);
  }
}

function downloadTemplate() {
  exportJSON("player-template.json", [
    {
      Person: "",
      Name: "",
      English: "",
      Nation: "",
      Club: "",
      Season: "",
      Series: "普通",
      Code: "",
      Asset: "",
      Stars: null,
      SourceOVR: null,
      Pos: "",
      Familiar: Object.fromEntries((store.dict.positions || []).map((k: string) => [k, 0])),
      Foot: "",
      Height: null,
      Weight: null,
      Age: null,
      Weak: null,
      Usage: null,
      Health: null,
      Stability: null,
      Raw: Object.fromEntries(Object.keys(store.dict.fields || {}).map((k) => [k, null])),
      Innate: [],
      Learn: [],
      AI: [],
    },
  ]);
}

async function onImportFile(e: Event) {
  const el = e.target as HTMLInputElement;
  const f = el.files?.[0];
  el.value = "";
  if (!f) return;
  importReport.value = null;
  try {
    if (f.size > 16 * 1024 * 1024) throw Error("单批上限 16MB");
    const txt = (await f.text()).trim();
    importRows.value = txt.startsWith("[")
      ? JSON.parse(txt)
      : txt.split(/\r?\n/).map((l) => JSON.parse(l));
    importReport.value = await store.api("players/import-preview", { Rows: importRows.value });
  } catch (err: any) {
    ElMessage.error(err.message);
  }
}

async function commitImport() {
  try {
    const res = await store.api("players/import", {
      Rows: importRows.value,
      Digest: importReport.value.digest,
      Reason: importReason.value,
    });
    importOpen.value = false;
    importRows.value = [];
    importReport.value = null;
    importReason.value = "";
    await store.refresh();
    ElMessage.success(`已入库 ${res.rows.length} 张`);
  } catch (err: any) {
    ElMessage.error(err.message);
  }
}
</script>

<template>
  <div class="col" style="gap: 14px">
    <div class="row between">
      <div>
        <div class="kicker">YF / PLAYERS</div>
        <h1 class="page-h1">球员管理</h1>
      </div>
      <div class="row">
        <button v-if="store.can('content.edit')" @click="importOpen = true">
          <Upload />批量入库
        </button>
        <button v-if="store.can('content.edit')" class="lime" @click="router.push('/players/new/edit')">
          <Plus />新建目标卡
        </button>
      </div>
    </div>

    <div class="tabs-bar">
      <button class="tab-chip" :class="{ active: series === '' }" @click="series = ''">
        全部 <span class="cnt">{{ store.rows.filter((i: any) => i.Kind === "players").length }}</span>
      </button>
      <button
        v-for="s in SERIES_KEYS"
        :key="s"
        class="tab-chip"
        :class="{ active: series === s }"
        @click="series = s"
      >
        {{ s }}
        <span class="cnt">
          {{ store.rows.filter((i: any) => i.Kind === "players" && (i.Draft || i.Versions?.at(-1))?.Series === s).length }}
        </span>
      </button>
    </div>

    <div class="row">
      <div class="row nowrap" style="position: relative; min-width: 240px; flex: 1; max-width: 340px">
        <Search style="position: absolute; left: 9px; opacity: 0.55" />
        <input v-model="q" style="width: 100%; padding-left: 32px" placeholder="名称 / 标识 / 俱乐部 / ID" />
      </div>
      <select v-model="origin">
        <option value="">现役+历史</option>
        <option value="现役">现役</option>
        <option value="历史">历史</option>
      </select>
      <select v-model="pos">
        <option value="">全部位置</option>
        <option v-for="p in store.dict.positions" :key="p" :value="p">{{ p }}</option>
      </select>
      <select v-model="stars">
        <option value="">全部星级</option>
        <option v-for="n in 5" :key="n" :value="String(n)">{{ n }}★</option>
      </select>
      <select v-model="status">
        <option value="">全部状态</option>
        <option v-for="st in ['已发布', '草稿', '已停用']" :key="st" :value="st">{{ st }}</option>
      </select>
    </div>

    <div class="table-wrap">
      <table class="table">
        <thead>
          <tr>
            <th>卡面</th>
            <th>球员 / 发行标识</th>
            <th>系列</th>
            <th>位置</th>
            <th>★</th>
            <th>OVR</th>
            <th>状态</th>
            <th>操作</th>
          </tr>
        </thead>
        <tbody>
          <tr v-for="i in shown" :key="i.ID">
            <td style="width: 56px">
              <div class="p-thumb" :class="`series-${(i.Draft || i.Versions?.at(-1))?.Series || '普通'}`">
                <img
                  v-if="store.getImage((i.Draft || i.Versions?.at(-1))?.Asset, 180)"
                  :src="store.getImage((i.Draft || i.Versions?.at(-1))?.Asset, 180)"
                />
              </div>
            </td>
            <td>
              <div style="font-weight: 800">{{ (i.Draft || i.Versions?.at(-1))?.Name }}</div>
              <div class="mono" style="font-size: 11px; color: var(--muted)">
                {{ i.Versions?.at(-1)?.Code || i.Draft?.Code || "—" }} · {{ i.ID.slice(0, 8) }}
              </div>
            </td>
            <td>
              <span class="pill" :class="seriesBadgeClass((i.Draft || i.Versions?.at(-1))?.Series)">
                {{ (i.Draft || i.Versions?.at(-1))?.Series || "—" }}
              </span>
            </td>
            <td class="mono" style="font-weight: 700">{{ (i.Draft || i.Versions?.at(-1))?.Pos || "—" }}</td>
            <td class="mono">{{ (i.Draft || i.Versions?.at(-1))?.Stars || "—" }}★</td>
            <td class="mono" style="font-size: 16px; font-weight: 900; color: var(--navy)">
              {{ i.Versions?.at(-1)?.OVR ?? "—" }}
            </td>
            <td>
              <div class="row" style="gap: 4px">
                <span class="pill" :class="statusPillClass(itemStatus(i, store.now))">
                  {{ itemStatus(i, store.now) }} · V{{ i.Versions?.length || 0 }}
                </span>
                <span v-if="i.Draft" class="pill pink">草稿</span>
              </div>
            </td>
            <td>
              <div class="row" style="gap: 4px">
                <button class="sm" @click="router.push(`/players/${i.ID}/edit`)">
                  {{ store.can("content.edit") ? "编辑" : "查看" }}
                </button>
                <button
                  v-if="store.can('content.edit')"
                  class="sm"
                  @click="router.push({ path: '/players/new/edit', query: { copy: i.ID } })"
                >
                  复制
                </button>
                <button v-if="i.Versions?.length" class="sm ghost" @click="showRefs(i)">引用</button>
                <button
                  v-if="i.Versions?.length && !i.Disabled && store.can('player.commit')"
                  class="sm danger"
                  @click="disableCard(i)"
                >
                  停用
                </button>
              </div>
            </td>
          </tr>
          <tr v-if="!shown.length">
            <td colspan="8" style="text-align: center; padding: 36px" class="mono">
              暂无发行记录
            </td>
          </tr>
        </tbody>
      </table>
    </div>

    <div class="row between" v-if="players.length > 24">
      <button class="sm" :disabled="page === 0" @click="page--"><ChevronLeft />上一页</button>
      <span class="mono" style="font-size: 12px">{{ page + 1 }} / {{ Math.ceil(players.length / 24) }}</span>
      <button class="sm" :disabled="(page + 1) * 24 >= players.length" @click="page++">下一页<ChevronRight /></button>
    </div>

    <el-drawer v-model="importOpen" title="批量入库 · JSON / JSONL" size="min(560px, 100vw)">
      <div class="col" style="gap: 12px">
        <div class="row">
          <button @click="downloadTemplate"><Download />空白模板</button>
          <label class="upload-btn">
            上传 JSON / JSONL
            <input type="file" accept=".json,.jsonl" hidden @change="onImportFile" />
          </label>
        </div>
        <template v-if="importReport">
          <div class="row">
            <span class="pill ok">通过 {{ importReport.rows.length }}</span>
            <span class="pill" :class="importReport.issues.length ? 'danger' : 'muted'">
              待修 {{ importReport.issues.length }}
            </span>
          </div>
          <template v-if="importReport.issues.length">
            <button class="sm" @click="exportJSON('import-issues.json', importReport.issues)">导出错误</button>
            <div v-for="v in importReport.issues" :key="v.line" class="mono" style="font-size: 12px; color: var(--danger)">
              #{{ v.line }} {{ v.name }} · {{ v.error }}
            </div>
          </template>
          <template v-else>
            <pre class="mono" style="background: var(--navy-deep); color: #e2e8f0; padding: 10px; border-radius: 8px; max-height: 260px; overflow: auto; font-size: 11px">{{ JSON.stringify(importReport.rows, null, 2) }}</pre>
            <input v-model="importReason" placeholder="入库原因 *" />
            <button
              v-if="store.can('player.commit')"
              class="navy"
              :disabled="!importReason.trim()"
              @click="commitImport"
            >
              确认整批入库
            </button>
          </template>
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
.p-thumb {
  width: 40px;
  aspect-ratio: 3 / 4;
  border-radius: 5px;
  overflow: hidden;
  border: 1.5px solid var(--s-accent, var(--navy));
  background: var(--navy-deep);
}
.p-thumb img {
  width: 100%;
  height: 100%;
  object-fit: cover;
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
</style>
