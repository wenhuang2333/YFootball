<script setup lang="ts">
import { ref, computed } from "vue";
import { useAppStore } from "../app/store";
import { ElMessage, ElDrawer } from "element-plus";
import { Plus } from "lucide-vue-next";

const store = useAppStore();
const ruleNames = ["青训周期（天）", "训练升级费用（欧元）", "每级自由点"];
const bounds: Record<string, string> = {
  "青训周期（天）": "90 – 365",
  "训练升级费用（欧元）": "1 – 10,000,000",
  "每级自由点": "1 – 10",
};

const rules = computed(() => store.rows.filter((i: any) => i.Kind === "rules"));
const open = ref(false);
const editing = ref<any>(null);
const form = ref({ Name: ruleNames[0], Value: 90 });
const preview = ref<any>(null);
const reason = ref("");
const busy = ref(false);

async function startEdit(item?: any) {
  if (item) {
    await store.hydrate(item);
    editing.value = item;
    const base = item.Draft || item.Versions?.at(-1);
    form.value = { Name: base.Name, Value: base.Value };
  } else {
    editing.value = { ID: "new", Edit: 0, Kind: "rules", Versions: [] };
    form.value = { Name: ruleNames[0], Value: 90 };
  }
  preview.value = null;
  reason.value = "";
  open.value = true;
}

async function saveAndPreview() {
  busy.value = true;
  try {
    const saved = await store.api(
      `rules/${editing.value.ID}/draft`,
      { Form: form.value },
      editing.value.Edit,
    );
    editing.value = { ...editing.value, ...saved };
    preview.value = await store.api(
      `rules/${editing.value.ID}/preview`,
      {},
      editing.value.Edit,
    );
    await store.refresh();
  } catch (e: any) {
    ElMessage.error(e.message);
  } finally {
    busy.value = false;
  }
}

async function publish() {
  if (!preview.value || !reason.value.trim()) return;
  busy.value = true;
  try {
    await store.api(
      `rules/${editing.value.ID}/publish`,
      { Digest: preview.value.digest, Reason: reason.value.trim() },
      editing.value.Edit,
    );
    open.value = false;
    await store.refresh();
    ElMessage.success("参数已发布");
  } catch (e: any) {
    ElMessage.error(e.message);
  } finally {
    busy.value = false;
  }
}
</script>

<template>
  <div class="col" style="gap: 14px">
    <div class="row between">
      <div>
        <div class="kicker">YF / RULES</div>
        <h1 class="page-h1">游戏参数</h1>
      </div>
      <button v-if="store.can('content.edit')" class="lime" @click="startEdit()">
        <Plus />新建参数
      </button>
    </div>

    <div class="table-wrap">
      <table class="table">
        <thead>
          <tr><th>参数</th><th>允许范围</th><th>当前值</th><th>版本</th><th>操作</th></tr>
        </thead>
        <tbody>
          <tr v-for="i in rules" :key="i.ID">
            <td style="font-weight: 800">{{ i.Draft?.Name || i.Versions?.at(-1)?.Name }}</td>
            <td class="mono" style="color: var(--muted)">{{ bounds[i.Versions?.at(-1)?.Name || i.Draft?.Name] || "—" }}</td>
            <td class="mono" style="font-size: 18px; font-weight: 900; color: var(--navy)">
              {{ i.Versions?.at(-1)?.Value ?? i.Draft?.Value }}
            </td>
            <td>
              <span class="pill ok mono">V{{ i.Versions?.length || 0 }}</span>
              <span v-if="i.Draft" class="pill pink" style="margin-left: 4px">草稿</span>
            </td>
            <td>
              <button class="sm" @click="startEdit(i)">{{ store.can("content.edit") ? "修订" : "查看" }}</button>
            </td>
          </tr>
          <tr v-if="!rules.length">
            <td colspan="5" style="text-align: center; padding: 36px" class="mono">暂无自定义参数</td>
          </tr>
        </tbody>
      </table>
    </div>

    <el-drawer v-model="open" title="参数修订" size="min(420px, 100vw)">
      <div class="col" style="gap: 12px">
        <label class="field">
          <span>参数</span>
          <select v-model="form.Name" :disabled="!!editing?.Versions?.length">
            <option v-for="k in ruleNames" :key="k" :value="k">{{ k }}</option>
          </select>
        </label>
        <label class="field">
          <span>数值 ({{ bounds[form.Name] }})</span>
          <input class="mono" type="number" v-model.number="form.Value" />
        </label>
        <div v-if="preview" class="panel" style="background: var(--lime); box-shadow: none">
          <div class="mono" style="font-weight: 800">{{ preview.summary }}</div>
        </div>
        <div class="row">
          <button v-if="store.can('content.edit')" class="lime" :disabled="busy" @click="saveAndPreview">
            保存并试算
          </button>
        </div>
        <template v-if="preview && store.publishRight('rules')">
          <label class="field">
            <span>发布原因 *</span>
            <input v-model="reason" />
          </label>
          <button class="navy" :disabled="busy || !reason.trim()" @click="publish">确认发布</button>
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
</style>
