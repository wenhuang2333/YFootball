<script setup lang="ts">
import { computed, ref } from "vue";
const props = defineProps<{
  before?: Record<string, any> | null;
  after?: Record<string, any> | null;
  references?: string[];
}>();

const rawOpen = ref(false);
const rows = computed(() => {
  const a = props.before || {};
  const b = props.after || {};
  const keys = Array.from(new Set([...Object.keys(a), ...Object.keys(b)]));
  return keys
    .filter((k) => JSON.stringify(a[k]) !== JSON.stringify(b[k]))
    .map((k) => ({
      key: k,
      from: formatVal(a[k]),
      to: formatVal(b[k]),
    }));
});

function formatVal(v: any): string {
  if (v === undefined || v === null || v === "") return "—";
  if (typeof v === "object") {
    const s = JSON.stringify(v);
    return s.length > 88 ? s.slice(0, 88) + "…" : s;
  }
  return String(v);
}
</script>

<template>
  <div class="col" style="gap: 8px">
    <div class="row between">
      <div class="row">
        <span class="pill navy">DIFF · {{ rows.length }}</span>
        <span v-if="references?.length" class="pill peach">引用 {{ references.join(" / ") }}</span>
      </div>
      <button class="sm ghost" @click="rawOpen = !rawOpen">
        {{ rawOpen ? "表格" : "JSON" }}
      </button>
    </div>

    <div v-if="!rows.length" class="mono" style="font-size: 12px; color: var(--muted)">无变更项</div>
    <pre v-else-if="rawOpen" class="vd-pre mono">{{ JSON.stringify({ before, after }, null, 2) }}</pre>
    <div v-else class="table-wrap" style="box-shadow: none">
      <table class="table">
        <thead>
          <tr>
            <th>字段</th>
            <th>旧值</th>
            <th>新值</th>
          </tr>
        </thead>
        <tbody>
          <tr v-for="r in rows" :key="r.key">
            <td class="mono" style="font-weight: 700; color: var(--navy)">{{ r.key }}</td>
            <td class="mono" style="color: #9f1239; font-size: 12px; max-width: 240px; overflow-wrap: anywhere">{{ r.from }}</td>
            <td class="mono" style="color: #166534; font-size: 12px; max-width: 240px; overflow-wrap: anywhere">{{ r.to }}</td>
          </tr>
        </tbody>
      </table>
    </div>
  </div>
</template>

<style scoped>
.vd-pre {
  background: var(--navy-deep);
  color: #e2e8f0;
  padding: 12px;
  border-radius: 8px;
  max-height: 280px;
  overflow: auto;
  font-size: 11px;
  margin: 0;
}
</style>
