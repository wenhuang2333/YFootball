<script setup lang="ts">
import { ref } from "vue";
import { useAppStore } from "../app/store";
import { ElMessage } from "element-plus";
import { ArrowUpRight } from "lucide-vue-next";

const store = useAppStore();
const user = ref(store.user || "111");
const password = ref("");
const loading = ref(false);

async function submit() {
  loading.value = true;
  try {
    await store.login(user.value, password.value);
    password.value = "";
  } catch (e: any) {
    ElMessage.error(e.message);
  } finally {
    loading.value = false;
  }
}
</script>

<template>
  <section class="login-bg">
    <form class="login-card" @submit.prevent="submit">
      <div class="row between">
        <div class="login-logo">
          <span class="mark">Y</span> Football
        </div>
        <span class="pill lime mono">{{ store.localMode ? "LOCAL" : "OPS" }}</span>
      </div>
      <div class="login-title">运营中心</div>
      <div class="kicker" style="color: var(--violet); margin-bottom: 20px">
        ADMIN CONSOLE · 2027
      </div>

      <div class="col" style="gap: 12px">
        <label class="field">
          <span>ACCOUNT</span>
          <input v-model="user" autocomplete="username" />
        </label>
        <label class="field">
          <span>PASSWORD</span>
          <input v-model="password" type="password" autocomplete="current-password" />
        </label>
        <button class="navy" type="submit" :disabled="loading" style="height: 42px; margin-top: 4px">
          登录 <ArrowUpRight />
        </button>
      </div>
    </form>
  </section>
</template>

<style scoped>
.login-bg {
  min-height: 100vh;
  display: grid;
  place-items: center;
  padding: 20px;
  background:
    radial-gradient(rgba(15, 29, 77, 0.25) 1.2px, transparent 1.6px) 0 0 / 20px 20px,
    linear-gradient(135deg, #c7b8ff 0%, #dcd4ff 48%, #c3e2ff 100%);
}
.login-card {
  width: min(400px, 94vw);
  background: #ffffff;
  border: 2.5px solid var(--navy);
  border-radius: 14px;
  box-shadow: 10px 10px 0 var(--navy), 14px 14px 0 var(--violet);
  padding: 36px 32px;
}
.login-logo {
  display: flex;
  align-items: center;
  gap: 8px;
  font: italic 900 24px/1 var(--font-sans);
  color: var(--navy);
}
.mark {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 30px;
  height: 30px;
  background: var(--navy);
  color: var(--lime);
  border-radius: 6px;
  transform: skew(-8deg);
}
.login-title {
  font-size: 36px;
  font-weight: 900;
  letter-spacing: -0.04em;
  margin-top: 28px;
  color: var(--navy);
}
</style>
