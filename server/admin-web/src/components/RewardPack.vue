<script setup lang="ts">
defineProps<{ pack: any[]; title: string; disabled?: boolean }>();
const items = ["欧元", "小经验书", "中经验书", "大经验书", "技能特训券"];
</script>

<template>
  <div class="rp-box">
    <div class="row between">
      <span class="kicker">{{ title }} · {{ pack.length }}</span>
      <button class="sm" :disabled="disabled" @click="pack.push({ Item: '小经验书', Amount: 1 })">
        ＋ 项
      </button>
    </div>
    <div v-if="pack.length" class="col" style="gap: 6px; margin-top: 8px">
      <div v-for="(r, n) in pack" :key="n" class="row nowrap">
        <select v-model="r.Item" :disabled="disabled" style="flex: 1">
          <option v-for="it in items" :key="it" :value="it">{{ it }}</option>
        </select>
        <input class="mono" type="number" min="1" :disabled="disabled" v-model.number="r.Amount" style="width: 110px" />
        <button class="sm danger" :disabled="disabled" @click="pack.splice(n, 1)">×</button>
      </div>
    </div>
  </div>
</template>

<style scoped>
.rp-box {
  border: 1.5px dashed var(--navy);
  border-radius: 8px;
  padding: 10px;
  background: #faf9ff;
}
</style>
