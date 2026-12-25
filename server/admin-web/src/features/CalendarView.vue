<script setup lang="ts">
import { ref, computed } from "vue";
import { useRouter } from "vue-router";
import { useAppStore } from "../app/store";
import { itemStatus, fmtShortTime } from "../app/series";
import { ElDatePicker } from "element-plus";

const store = useAppStore();
const router = useRouter();
const baseDate = ref(new Date());
const days = ref(7);
const kindFilter = ref("");
const q = ref("");

function dayStart(n: number) {
  const d = new Date(baseDate.value);
  d.setHours(0, 0, 0, 0);
  return +d + 86400000 * n;
}

const filtered = computed(() =>
  store.schedule.filter((i: any) => {
    if (kindFilter.value && i.Kind !== kindFilter.value) return false;
    const label = i.Draft?.Name || i.Versions.at(-1).Name;
    if (q.value && !label.toLowerCase().includes(q.value.toLowerCase())) return false;
    return true;
  }),
);

function itemsOn(n: number) {
  const s = dayStart(n);
  const e = dayStart(n + 1);
  return filtered.value.filter((i: any) => {
    const v = i.Versions.at(-1);
    return Date.parse(v.Notice) < e && Date.parse(v.End) > s;
  });
}

function dayCounts(n: number) {
  const s = dayStart(n);
  const e = dayStart(n + 1);
  const list = itemsOn(n);
  return {
    notice: list.filter((i: any) => Date.parse(i.Versions.at(-1).Start) > s && !i.Ended).length,
    open: list.filter((i: any) => Date.parse(i.Versions.at(-1).Start) < e && !i.Paused && !i.Ended).length,
    ending: list.filter((i: any) => Date.parse(i.Versions.at(-1).End) <= e).length,
  };
}
</script>

<template>
  <div class="col" style="gap: 14px">
    <div class="row between">
      <div>
        <div class="kicker">YF / CALENDAR</div>
        <h1 class="page-h1">运营日历</h1>
      </div>
      <div class="row">
        <input v-model="q" placeholder="筛选名称" style="width: 180px" />
        <select v-model="kindFilter">
          <option value="">全部</option>
          <option value="pools">卡池</option>
          <option value="events">活动</option>
        </select>
        <el-date-picker v-model="baseDate" :clearable="false" style="width: 160px" />
        <button class="navy" @click="days = days === 7 ? 1 : 7">
          {{ days === 7 ? "周视图" : "日视图" }}
        </button>
      </div>
    </div>

    <div class="cal-grid" :style="{ gridTemplateColumns: days === 1 ? '1fr' : 'repeat(auto-fill, minmax(220px, 1fr))' }">
      <div v-for="n in days" :key="n" class="panel cal-day">
        <div class="row between" style="border-bottom: 2px solid var(--navy); padding-bottom: 8px">
          <b class="mono">{{ new Date(dayStart(n - 1)).toLocaleDateString("zh-CN", { month: "2-digit", day: "2-digit", weekday: "short" }) }}</b>
          <div class="row" style="gap: 4px">
            <span class="pill lavender mono" title="预告">{{ dayCounts(n - 1).notice }}</span>
            <span class="pill lime mono" title="开放">{{ dayCounts(n - 1).open }}</span>
            <span class="pill peach mono" title="到期">{{ dayCounts(n - 1).ending }}</span>
          </div>
        </div>
        <div class="col" style="gap: 6px; margin-top: 10px">
          <button
            v-for="i in itemsOn(n - 1)"
            :key="i.ID"
            class="cal-item"
            :class="i.Kind === 'events' ? 'pink' : 'lime'"
            @click="router.push(`/${i.Kind}/${i.ID}/edit`)"
          >
            <span class="cal-name">{{ i.Draft?.Name || i.Versions.at(-1).Name }}</span>
            <span class="mono" style="font-size: 10px">
              {{ itemStatus(i, store.now) }} · {{ fmtShortTime(i.Versions.at(-1).End) }}
            </span>
          </button>
          <span v-if="!itemsOn(n - 1).length" class="mono" style="font-size: 11px; color: var(--muted)">—</span>
        </div>
      </div>
    </div>
  </div>
</template>

<style scoped>
.page-h1 {
  margin: 4px 0 0;
  font-size: 32px;
  color: var(--navy);
  letter-spacing: -0.03em;
}
.cal-grid {
  display: grid;
  gap: 12px;
}
.cal-day {
  min-height: 200px;
}
.cal-item {
  width: 100%;
  flex-direction: column;
  align-items: flex-start;
  padding: 8px 10px;
  gap: 2px;
  text-align: left;
  white-space: normal;
}
.cal-name {
  font-size: 13px;
  font-weight: 800;
}
</style>
