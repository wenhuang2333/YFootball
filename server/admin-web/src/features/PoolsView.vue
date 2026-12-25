<script setup lang="ts">
import { ref, computed, watch } from "vue";
import { useRouter } from "vue-router";
import { useAppStore } from "../app/store";
import { itemStatus, statusPillClass, fmtShortTime, fmtPct } from "../app/series";
import ScheduleEditor from "../components/ScheduleEditor.vue";
import { Plus, Search } from "lucide-vue-next";

const store = useAppStore();
const router = useRouter();
const q = ref("");
const statusFilter = ref("");

const actionOpen = ref(false);
const actionMode = ref<"reschedule" | "extend" | "pause" | "resume" | "end">("pause");
const actionItem = ref<any>(null);

const pools = computed(() =>
  store.rows
    .filter((i: any) => i.Kind === "pools")
    .filter((i: any) => {
      const st = itemStatus(i, store.now);
      if (statusFilter.value && (statusFilter.value === "草稿" ? !i.Draft : st !== statusFilter.value))
        return false;
      const nm = i.Draft?.Name || i.Versions?.at(-1)?.Name || "";
      if (q.value && !`${nm} ${i.ID}`.toLowerCase().includes(q.value.toLowerCase())) return false;
      return true;
    })
    .sort((a: any, b: any) => (a.Versions?.at(-1)?.Sort || 0) - (b.Versions?.at(-1)?.Sort || 0)),
);

watch(
  pools,
  (list) => {
    for (const p of list) {
      const asset = (p.Draft || p.Versions?.at(-1))?.Asset;
      if (asset) store.loadImage(asset, 640);
    }
  },
  { immediate: true },
);

function openAction(i: any, mode: typeof actionMode.value) {
  actionItem.value = i;
  actionMode.value = mode;
  actionOpen.value = true;
}
</script>

<template>
  <div class="col" style="gap: 14px">
    <div class="row between">
      <div>
        <div class="kicker">YF / POOLS</div>
        <h1 class="page-h1">卡池管理</h1>
      </div>
      <button v-if="store.can('content.edit')" class="lime" @click="router.push('/pools/new/edit')">
        <Plus />新建卡池
      </button>
    </div>

    <div class="row">
      <div class="row nowrap" style="position: relative; min-width: 240px; flex: 1; max-width: 340px">
        <Search style="position: absolute; left: 9px; opacity: 0.55" />
        <input v-model="q" style="width: 100%; padding-left: 32px" placeholder="卡池名 / ID" />
      </div>
      <select v-model="statusFilter">
        <option value="">全部状态</option>
        <option v-for="s in ['草稿', '已排期', '预告', '开放中', '暂停', '已结束']" :key="s" :value="s">{{ s }}</option>
      </select>
    </div>

    <div class="table-wrap">
      <table class="table">
        <thead>
          <tr>
            <th>横幅</th>
            <th>名称</th>
            <th>档期</th>
            <th>普通 / 目标</th>
            <th>出货率</th>
            <th>单价</th>
            <th>状态</th>
            <th>操作</th>
          </tr>
        </thead>
        <tbody>
          <tr v-for="i in pools" :key="i.ID">
            <td style="width: 112px">
              <div class="b-thumb">
                <img
                  v-if="store.getImage((i.Draft || i.Versions?.at(-1))?.Asset, 640)"
                  :src="store.getImage((i.Draft || i.Versions?.at(-1))?.Asset, 640)"
                />
              </div>
            </td>
            <td>
              <div style="font-weight: 800">{{ i.Draft?.Name || i.Versions?.at(-1)?.Name }}</div>
              <div class="mono" style="font-size: 11px; color: var(--muted)">{{ i.ID.slice(0, 8) }}</div>
            </td>
            <td class="mono" style="font-size: 12px">
              <template v-if="i.Versions?.length">
                {{ fmtShortTime(i.Versions.at(-1).Start) }} → {{ fmtShortTime(i.Versions.at(-1).End) }}
              </template>
              <span v-else>—</span>
            </td>
            <td class="mono">
              {{ i.Versions?.at(-1)?.NormalCount ?? "—" }} / {{ i.Versions?.at(-1)?.TargetCount ?? i.Draft?.TargetCount ?? 0 }}
            </td>
            <td class="mono" style="font-weight: 800; color: var(--violet)">
              {{ fmtPct(i.Versions?.at(-1)?.Total ?? i.Draft?.Total ?? 0) }}
            </td>
            <td class="mono">
              €{{ (i.Versions?.at(-1)?.Price ?? i.Draft?.Price ?? 0).toLocaleString() }}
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
                <button class="sm" @click="router.push(`/pools/${i.ID}/edit`)">
                  {{ store.can("content.edit") ? "编辑" : "查看" }}
                </button>
                <button
                  v-if="store.can('content.edit')"
                  class="sm"
                  @click="router.push({ path: '/pools/new/edit', query: { copy: i.ID } })"
                >
                  复制
                </button>
                <template v-if="store.publishRight('pools') && i.Versions?.length && itemStatus(i, store.now) !== '已结束'">
                  <button class="sm" @click="openAction(i, i.Paused ? 'resume' : 'pause')">
                    {{ i.Paused ? "恢复" : "暂停" }}
                  </button>
                  <button v-if="store.now < Date.parse(i.Versions.at(-1).Start)" class="sm" @click="openAction(i, 'reschedule')">改期</button>
                  <button class="sm" @click="openAction(i, 'extend')">延期</button>
                  <button class="sm danger" @click="openAction(i, 'end')">结束</button>
                </template>
              </div>
            </td>
          </tr>
          <tr v-if="!pools.length">
            <td colspan="8" style="text-align: center; padding: 36px" class="mono">暂无卡池</td>
          </tr>
        </tbody>
      </table>
    </div>

    <ScheduleEditor
      v-model="actionOpen"
      :mode="actionMode"
      :target-item="actionItem"
    />
  </div>
</template>

<style scoped>
.page-h1 {
  margin: 4px 0 0;
  font-size: 32px;
  color: var(--navy);
  letter-spacing: -0.03em;
}
.b-thumb {
  width: 96px;
  aspect-ratio: 16 / 9;
  border-radius: 6px;
  overflow: hidden;
  background: var(--navy-deep);
  border: 1.5px solid var(--navy);
}
.b-thumb img {
  width: 100%;
  height: 100%;
  object-fit: cover;
}
</style>
