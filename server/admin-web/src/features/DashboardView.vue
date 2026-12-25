<script setup lang="ts">
import { ref, computed } from "vue";
import { useRouter } from "vue-router";
import { useAppStore } from "../app/store";
import {
  SERIES_KEYS,
  itemStatus,
  statusPillClass,
  seriesBadgeClass,
  fmtTime,
  fmtBytes,
} from "../app/series";
import { ArrowUpRight, HardDrive, Plus } from "lucide-vue-next";

const store = useAppStore();
const router = useRouter();
const period = ref(7);
const onlyDraft = ref(false);

const openCount = computed(
  () => store.schedule.filter((i: any) => itemStatus(i, store.now) === "开放中").length,
);
const draftCount = computed(() => store.rows.filter((i: any) => i.Draft).length);
const totalAssets = computed(
  () => Object.keys(store.data.assets || {}).length + (store.localCards.count || 0),
);
const chart = computed<number[]>(
  () => store.data.metrics?.days?.slice(-period.value) || [],
);
const recent = computed(() =>
  store.rows
    .filter((i: any) => !onlyDraft.value || i.Draft)
    .slice()
    .reverse()
    .slice(0, 8),
);

function editRoute(i: any) {
  if (i.Kind === "rules") router.push("/rules");
  else router.push(`/${i.Kind}/${i.ID}/edit`);
}

function goSeries(s: string) {
  router.push({ path: "/assets", query: { series: s } });
}
</script>

<template>
  <div class="col" style="gap: 18px">
    <div class="row between">
      <div>
        <div class="kicker">YF / DASHBOARD</div>
        <h1 class="page-h1">数据总览</h1>
      </div>
      <div class="row" v-if="store.can('content.edit')">
        <button class="lime" @click="router.push('/players/new/edit')"><Plus />目标卡</button>
        <button @click="router.push('/pools/new/edit')"><Plus />卡池</button>
        <button @click="router.push('/events/new/edit')"><Plus />活动</button>
      </div>
    </div>

    <!-- 4 KPI cards -->
    <div class="kpi-grid">
      <button class="kpi" style="background: var(--lime)" @click="router.push('/players')">
        <div class="row between"><span>已发布球员</span><ArrowUpRight /></div>
        <strong class="mono">{{ String(store.cards.length).padStart(2, "0") }}</strong>
      </button>
      <button class="kpi" style="background: var(--lavender)" @click="router.push('/assets')">
        <div class="row between"><span>就绪素材</span><ArrowUpRight /></div>
        <strong class="mono">{{ totalAssets.toLocaleString() }}</strong>
      </button>
      <button class="kpi" style="background: var(--peach)" @click="router.push('/calendar')">
        <div class="row between"><span>开放档期</span><ArrowUpRight /></div>
        <strong class="mono">{{ String(openCount).padStart(2, "0") }}</strong>
      </button>
      <button class="kpi" style="background: var(--pink)" @click="onlyDraft = !onlyDraft">
        <div class="row between"><span>待发布草稿</span><ArrowUpRight /></div>
        <strong class="mono">{{ String(draftCount).padStart(2, "0") }}</strong>
      </button>
    </div>

    <!-- 7-Series Reserved Slot Strip -->
    <div class="panel navy-edge">
      <div class="row between" style="margin-bottom: 12px">
        <div class="row">
          <span class="kicker" style="color: var(--navy)">7-SERIES SLOTS</span>
          <span class="pill navy mono">FULL_ART</span>
        </div>
        <span class="mono" style="font-size: 11px; color: var(--muted)">
          <HardDrive style="width: 12px; height: 12px; vertical-align: -2px" />
          {{ (store.localCards.count || 0).toLocaleString() }} · {{ fmtBytes(store.localCards.bytes) }}
        </span>
      </div>

      <div class="series-strip">
        <button
          v-for="s in SERIES_KEYS"
          :key="s"
          class="series-slot"
          :class="`series-${s}`"
          @click="goSeries(s)"
        >
          <div class="row between" style="width: 100%">
            <span class="pill" :class="seriesBadgeClass(s)" style="font-size: 10px">{{ s }}</span>
            <span class="mono" style="font-size: 9px; color: var(--muted)">
              {{ s === "普通" ? "LOCAL" : "UPLOAD" }}
            </span>
          </div>
          <div class="mono slot-num">{{ (store.seriesCounts[s] || 0).toLocaleString() }}</div>
          <div class="mono" style="font-size: 10px; color: var(--muted)">
            {{ ["Time", "History", "Glory", "King"].includes(s) ? "HISTORY" : "ACTIVE" }}
          </div>
        </button>
      </div>
    </div>

    <div class="dash-pair">
      <div class="panel">
        <div class="row between">
          <div class="row">
            <span class="kicker" style="color: var(--navy)">DAU</span>
            <span class="pill muted mono">
              {{ store.data.metrics ? fmtTime(store.data.metrics.asOf) : "NO SOURCE" }}
            </span>
          </div>
          <button class="sm" @click="period = period === 7 ? 30 : 7">{{ period }}d</button>
        </div>
        <div class="mono" style="font-size: 38px; font-weight: 900; margin: 10px 0; color: var(--navy)">
          {{ chart.at(-1) ?? "—" }}
        </div>
        <div class="bars">
          <div
            v-for="(v, n) in chart"
            :key="n"
            class="bar"
            :style="{ height: `${Math.max(4, (100 * v) / Math.max(1, ...chart))}%` }"
          >
            <em class="mono">{{ v }}</em>
          </div>
        </div>
        <div class="row between mono" style="font-size: 11px; color: var(--muted)">
          <span>-{{ period - 1 }}d</span>
          <span>TODAY</span>
        </div>
      </div>

      <div class="panel dark">
        <div class="kicker" style="color: var(--lime)">QUICK OPS</div>
        <h2 style="margin: 8px 0 16px; font-size: 24px">快速入口</h2>
        <div class="col" style="gap: 8px">
          <button class="lime" style="justify-content: space-between" @click="router.push('/assets')">
            <span>素材库 · {{ (store.localCards.count || 0).toLocaleString() }} 索引</span><ArrowUpRight />
          </button>
          <button style="justify-content: space-between" @click="router.push('/players/new/edit')">
            <span>新增非普通目标卡</span><ArrowUpRight />
          </button>
          <button style="justify-content: space-between" @click="router.push('/pools/new/edit')">
            <span>编排限时卡池</span><ArrowUpRight />
          </button>
          <button style="justify-content: space-between" @click="router.push('/events/new/edit')">
            <span>编排活动对战</span><ArrowUpRight />
          </button>
        </div>
      </div>
    </div>

    <div class="panel">
      <div class="row between" style="margin-bottom: 10px">
        <span class="kicker" style="color: var(--navy)">{{ onlyDraft ? "DRAFTS" : "RECENT" }}</span>
        <button class="sm" @click="onlyDraft = !onlyDraft">{{ onlyDraft ? "全部" : "仅草稿" }}</button>
      </div>
      <div v-if="recent.length" class="col" style="gap: 6px">
        <button
          v-for="i in recent"
          :key="i.ID"
          class="recent-row"
          @click="editRoute(i)"
        >
          <span class="pill navy mono" style="font-size: 10px">{{ i.Kind.toUpperCase() }}</span>
          <b style="flex: 1; text-align: left">{{ i.Draft?.Name || i.Versions?.at(-1)?.Name || i.ID }}</b>
          <span class="pill" :class="statusPillClass(i.Draft ? '草稿' : itemStatus(i, store.now))">
            {{ i.Draft ? "草稿" : itemStatus(i, store.now) }}
          </span>
          <span class="mono" style="font-size: 11px; color: var(--muted)">V{{ i.Versions?.length || 0 }}</span>
        </button>
      </div>
      <div v-else class="mono" style="font-size: 12px; color: var(--muted)">—</div>
    </div>
  </div>
</template>

<style scoped>
.page-h1 {
  margin: 4px 0 0;
  font-size: 32px;
  letter-spacing: -0.03em;
  color: var(--navy);
}
.kpi-grid {
  display: grid;
  grid-template-columns: repeat(4, minmax(0, 1fr));
  gap: 14px;
}
.kpi {
  display: flex;
  flex-direction: column;
  align-items: stretch;
  text-align: left;
  padding: 18px;
  border: 2px solid var(--navy);
  box-shadow: var(--shadow-navy);
  border-radius: 12px;
  gap: 12px;
}
.kpi strong {
  font-size: 40px;
  line-height: 1;
  letter-spacing: -0.04em;
  color: var(--navy-deep);
}
.series-strip {
  display: grid;
  grid-template-columns: repeat(7, minmax(110px, 1fr));
  gap: 10px;
  overflow-x: auto;
}
.series-slot {
  display: flex;
  flex-direction: column;
  align-items: flex-start;
  padding: 12px;
  gap: 8px;
  background: var(--surface);
  border: 2px solid var(--s-accent, var(--border));
  box-shadow: 3px 3px 0 var(--s-edge, var(--navy));
  border-radius: 10px;
}
.slot-num {
  font-size: 24px;
  font-weight: 900;
  color: var(--navy);
}
.dash-pair {
  display: grid;
  grid-template-columns: 1.55fr 1fr;
  gap: 14px;
}
.bars {
  height: 130px;
  display: flex;
  gap: 4px;
  align-items: flex-end;
  border-bottom: 2px solid var(--navy);
  margin-bottom: 8px;
  background: repeating-linear-gradient(0deg, rgba(15, 29, 77, 0.08) 0 1px, transparent 1px 32px);
}
.bar {
  flex: 1;
  position: relative;
  background: var(--violet);
  border: 1.5px solid var(--navy);
  border-bottom: 0;
  border-radius: 4px 4px 0 0;
}
.bar:last-child,
.bar:hover {
  background: var(--lime);
}
.bar em {
  display: none;
  position: absolute;
  top: -24px;
  left: 50%;
  transform: translateX(-50%);
  background: var(--navy);
  color: #fff;
  padding: 2px 5px;
  border-radius: 4px;
  font-size: 10px;
  font-style: normal;
}
.bar:hover em {
  display: block;
}
.recent-row {
  width: 100%;
  justify-content: flex-start;
  padding: 9px 12px;
  border-color: #dcdbd1;
  border-width: 1.5px;
  background: #faf9f5;
}
@media (max-width: 1000px) {
  .kpi-grid {
    grid-template-columns: repeat(2, 1fr);
  }
  .dash-pair {
    grid-template-columns: 1fr;
  }
  .series-strip {
    grid-template-columns: repeat(4, 1fr);
  }
}
</style>
