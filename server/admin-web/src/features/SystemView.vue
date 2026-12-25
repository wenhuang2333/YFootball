<script setup lang="ts">
import { ref } from "vue";
import { useAppStore } from "../app/store";
import { fmtTime, fmtBytes } from "../app/series";
import { ElMessage } from "element-plus";
import { RefreshCw, Search } from "lucide-vue-next";

const store = useAppStore();
const account = ref<any>({ User: "", Password: "", Permissions: [], Disabled: false, Revision: 0 });
const accountReason = ref("");
const auditQ = ref("");
const audit = ref<any>(null);

const rolePresets: Record<string, string[]> = {
  查看者: ["content.read", "metrics.read"],
  内容编辑: ["content.read", "content.edit", "asset.write"],
  发布审核: ["content.read", "player.commit", "pool.publish", "event.publish", "rules.publish", "asset.write"],
  运维审计: ["content.read", "audit.read", "backup.read", "metrics.read", "support.read"],
};

function selectAccount(k: string, v: any) {
  account.value = { User: k, Password: "", ...JSON.parse(JSON.stringify(v)) };
}

async function submitAccount() {
  if (!accountReason.value.trim()) {
    ElMessage.error("填写变更原因");
    return;
  }
  try {
    await store.api("accounts", {
      Change: account.value,
      Reason: accountReason.value.trim(),
    });
    account.value = { User: "", Password: "", Permissions: [], Disabled: false, Revision: 0 };
    accountReason.value = "";
    await store.refresh();
    ElMessage.success("权限已更新");
  } catch (e: any) {
    ElMessage.error(e.message);
  }
}

async function searchAudit(more = false) {
  try {
    const q = encodeURIComponent(auditQ.value);
    const cursor = more && audit.value ? `&cursor=${audit.value.next_cursor}` : "";
    const res = await store.api(`audit?q=${q}${cursor}`);
    if (more && audit.value) res.items = [...audit.value.items, ...res.items];
    audit.value = res;
  } catch (e: any) {
    ElMessage.error(e.message);
  }
}
</script>

<template>
  <div class="col" style="gap: 16px">
    <div class="row between">
      <div>
        <div class="kicker">YF / SYSTEM</div>
        <h1 class="page-h1">系统管理</h1>
      </div>
      <button class="sm" @click="store.refresh()"><RefreshCw />刷新状态</button>
    </div>

    <!-- Services Status Strip -->
    <div v-if="store.data.services" class="kpi-grid">
      <div class="panel">
        <div class="kicker">REDIS</div>
        <div class="mono svc-val">{{ store.data.services.redis }}</div>
      </div>
      <div class="panel">
        <div class="kicker">TRANSCODER</div>
        <div class="mono svc-val" :style="{ color: store.data.services.transcoder ? 'var(--ok)' : 'var(--danger)' }">
          {{ store.data.services.transcoder ? "ONLINE" : "OFFLINE" }}
        </div>
      </div>
      <div class="panel">
        <div class="kicker">QUEUE / FAIL / OUTBOX</div>
        <div class="mono svc-val">
          {{ store.data.services.pending }} / {{ store.data.services.failed }} / {{ store.data.services.outbox }}
        </div>
      </div>
      <div class="panel dark">
        <div class="kicker" style="color: var(--lime)">LOCAL INDEX</div>
        <div class="mono svc-val" style="color: #fff">
          {{ (store.localCards.count || 0).toLocaleString() }} · {{ fmtBytes(store.localCards.bytes) }}
        </div>
      </div>
    </div>

    <!-- Accounts & Permissions -->
    <div v-if="store.can('access.manage')" class="panel navy-edge col" style="gap: 12px">
      <div class="row between">
        <span class="kicker" style="color: var(--navy)">ACCOUNTS & RBAC</span>
        <button class="sm lime" @click="account = { User: '', Password: '', Permissions: [], Disabled: false, Revision: 0 }">
          ＋ 新账号
        </button>
      </div>
      <div class="row" style="gap: 6px">
        <button
          v-for="(v, k) in store.data.accounts"
          :key="k"
          class="sm"
          :class="{ navy: account.User === k, danger: (v as any).Disabled }"
          :disabled="k === store.user && (k === 'admin' || k === '111')"
          @click="selectAccount(String(k), v)"
        >
          {{ k }} {{ (v as any).Disabled ? "· 停用" : "" }}
        </button>
      </div>
      <div class="field-grid" style="grid-template-columns: repeat(auto-fit, minmax(200px, 1fr))">
        <label class="field">
          <span>账号</span>
          <input v-model="account.User" :disabled="!!account.Revision" />
        </label>
        <label class="field">
          <span>密码 (12–72B)</span>
          <input type="password" autocomplete="new-password" v-model="account.Password" placeholder="留空不变" />
        </label>
        <label class="field">
          <span>变更原因 *</span>
          <input v-model="accountReason" />
        </label>
      </div>

      <div class="row" style="gap: 6px">
        <span class="kicker">PRESETS</span>
        <button
          v-for="(perms, name) in rolePresets"
          :key="name"
          class="sm"
          @click="account.Permissions = [...perms]"
        >
          {{ name }}
        </button>
      </div>

      <div class="row" style="gap: 6px">
        <label v-for="p in store.data.permissions" :key="p" class="perm-chip mono">
          <input type="checkbox" :value="p" v-model="account.Permissions" style="border: 0; width: auto; padding: 0" />
          {{ p }}
        </label>
      </div>

      <div class="row between">
        <label class="row" style="cursor: pointer; font-weight: 700">
          <input type="checkbox" v-model="account.Disabled" style="width: auto" />
          停用账号
        </label>
        <button class="navy" :disabled="!account.User || !accountReason.trim()" @click="submitAccount">
          提交权限变更
        </button>
      </div>
    </div>

    <!-- Backup -->
    <div v-if="store.can('backup.read')" class="panel">
      <div class="kicker" style="color: var(--navy); margin-bottom: 8px">BACKUP REPORT</div>
      <pre class="mono" style="background: var(--navy-deep); color: #e2e8f0; padding: 12px; border-radius: 8px; margin: 0; overflow: auto; font-size: 11px">{{ JSON.stringify(store.data.backup || { status: "暂无演练报告" }, null, 2) }}</pre>
    </div>

    <!-- Audit -->
    <div v-if="store.can('audit.read')" class="panel col" style="gap: 10px">
      <div class="row between">
        <span class="kicker" style="color: var(--navy)">AUDIT LOG</span>
        <div class="row">
          <input v-model="auditQ" placeholder="操作 / 原因 / 请求号" style="width: 240px" />
          <button class="sm navy" @click="searchAudit(false)"><Search />检索</button>
          <button v-if="audit?.next_cursor" class="sm" @click="searchAudit(true)">更多</button>
        </div>
      </div>

      <div class="table-wrap" style="box-shadow: none">
        <table class="table">
          <thead>
            <tr><th>时间</th><th>操作者</th><th>动作</th><th>原因</th><th>回执</th></tr>
          </thead>
          <tbody>
            <tr
              v-for="(l, idx) in audit?.items || (store.data.logs || []).slice().reverse().filter((x: any) => !auditQ || JSON.stringify(x).includes(auditQ))"
              :key="idx"
            >
              <td class="mono" style="font-size: 11px; white-space: nowrap">{{ fmtTime(l.time) }}</td>
              <td class="mono" style="font-weight: 700">{{ l.user }}</td>
              <td class="mono">{{ l.action }}</td>
              <td>{{ l.reason || "—" }}</td>
              <td>
                <details>
                  <summary class="mono" style="cursor: pointer; font-size: 11px">{{ l.receipt?.request_id?.slice(-10) || "JSON" }}</summary>
                  <pre class="mono" style="font-size: 10px; max-width: 360px; overflow: auto">{{ JSON.stringify(l.receipt, null, 2) }}</pre>
                </details>
              </td>
            </tr>
          </tbody>
        </table>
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
.kpi-grid {
  display: grid;
  grid-template-columns: repeat(4, minmax(0, 1fr));
  gap: 12px;
}
.svc-val {
  font-size: 18px;
  font-weight: 900;
  margin-top: 6px;
}
.perm-chip {
  display: inline-flex;
  align-items: center;
  gap: 5px;
  padding: 5px 8px;
  border: 1.5px solid #cbd5e1;
  border-radius: 6px;
  font-size: 11px;
  background: #f8f7ff;
  cursor: pointer;
}
@media (max-width: 900px) {
  .kpi-grid {
    grid-template-columns: 1fr 1fr;
  }
}
</style>
