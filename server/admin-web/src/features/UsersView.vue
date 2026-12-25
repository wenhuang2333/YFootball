<script setup lang="ts">
import { ref } from "vue";
import { useAppStore } from "../app/store";
import { ElMessage } from "element-plus";
import { Search } from "lucide-vue-next";

const store = useAppStore();
const uid = ref("");
const reason = ref("");
const saveSearch = ref("");
const result = ref<any>(null);
const busy = ref(false);

async function lookup() {
  if (!uid.value.trim() || !reason.value.trim()) {
    ElMessage.error("填写账号与原因");
    return;
  }
  busy.value = true;
  result.value = null;
  try {
    const res = await store.api("support", {
      Form: { Name: uid.value.trim() },
      Reason: reason.value.trim(),
    });
    if (res.summary?.startsWith("[")) {
      result.value = JSON.parse(res.summary);
    } else {
      result.value = res.summary;
    }
    await store.refresh();
  } catch (e: any) {
    ElMessage.error(e.message);
  } finally {
    busy.value = false;
  }
}
</script>

<template>
  <div class="col" style="gap: 14px">
    <div>
      <div class="kicker">YF / SUPPORT · READ-ONLY</div>
      <h1 class="page-h1">玩家管理</h1>
    </div>

    <div class="panel navy-edge">
      <div class="row" style="align-items: flex-end">
        <label class="field" style="flex: 1; min-width: 220px">
          <span>账号 ID</span>
          <input v-model="uid" placeholder="exact user id" />
        </label>
        <label class="field" style="flex: 1; min-width: 220px">
          <span>查询原因 *</span>
          <input v-model="reason" placeholder="审计记录必填" />
        </label>
        <button class="navy" :disabled="busy" @click="lookup">
          <Search />只读查档
        </button>
      </div>
    </div>

    <template v-if="Array.isArray(result)">
      <input v-model="saveSearch" placeholder="过滤存档 / 批次 / 挑战 / 模板 ID" style="max-width: 360px" />
      <div
        v-for="s in result.filter((x) => !saveSearch || JSON.stringify(x).includes(saveSearch))"
        :key="s.ID"
        class="panel col"
      >
        <div class="row between">
          <span class="pill navy mono">SAVE · {{ s.ID }}</span>
          <div class="row">
            <span class="pill muted mono">卡 {{ s.Cards?.length || 0 }}</span>
            <span class="pill lavender mono">抽 {{ s.Batches?.length || 0 }}</span>
            <span class="pill pink mono">战 {{ s.Attempts?.length || 0 }}</span>
          </div>
        </div>
        <details v-for="(label, k) in { Cards: '持有卡', Batches: '抽取批次', Attempts: '活动挑战' }" :key="k">
          <summary class="mono" style="cursor: pointer; font-weight: 700">
            {{ label }} ({{ (s[k] || []).length }})
          </summary>
          <pre class="mono" style="background: var(--navy-deep); color: #e2e8f0; padding: 10px; border-radius: 8px; max-height: 220px; overflow: auto; font-size: 11px">{{ JSON.stringify(s[k] || [], null, 2) }}</pre>
        </details>
      </div>
    </template>
    <div v-else-if="result" class="panel mono">{{ result }}</div>
  </div>
</template>

<style scoped>
.page-h1 {
  margin: 4px 0 0;
  font-size: 32px;
  color: var(--navy);
  letter-spacing: -0.03em;
}
</style>
