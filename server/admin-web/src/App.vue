<script setup lang="ts">
import { ref, computed, onMounted, onUnmounted } from "vue";
import { useRoute, useRouter } from "vue-router";
import { useAppStore } from "./app/store";
import { fmtTime } from "./app/series";
import LoginView from "./features/LoginView.vue";
import { ElDialog, ElMessage } from "element-plus";
import {
  LayoutGrid,
  CalendarDays,
  Contact,
  Images,
  Layers,
  Flag,
  Users,
  SlidersHorizontal,
  ShieldCheck,
  RefreshCw,
  LogOut,
  Command,
  ChevronRight,
} from "lucide-vue-next";

const store = useAppStore();
const route = useRoute();
const router = useRouter();
const ready = ref(false);

const navItems = [
  { key: "dashboard", label: "数据总览", icon: LayoutGrid },
  { key: "calendar", label: "运营日历", icon: CalendarDays },
  { key: "players", label: "球员管理", icon: Contact },
  { key: "assets", label: "素材库", icon: Images },
  { key: "pools", label: "卡池管理", icon: Layers },
  { key: "events", label: "活动管理", icon: Flag },
  { key: "users", label: "玩家管理", icon: Users },
  { key: "rules", label: "游戏参数", icon: SlidersHorizontal },
  { key: "system", label: "系统管理", icon: ShieldCheck },
];

const activeKey = computed(() => {
  const seg = route.path.split("/")[1] || "dashboard";
  return seg;
});

function go(k: string) {
  store.paletteOpen = false;
  router.push(`/${k}`);
}

async function doRefresh() {
  try {
    await store.refresh();
  } catch (e: any) {
    ElMessage.error(e.message);
  }
}

async function doLogout() {
  await store.logout();
  router.replace("/dashboard");
}

let clockTimer: number | undefined;
function onKeydown(e: KeyboardEvent) {
  if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === "k" && store.token) {
    e.preventDefault();
    store.paletteOpen = !store.paletteOpen;
  }
}

onMounted(async () => {
  store.onAuthLost = () => router.replace("/dashboard");
  try {
    const cfg = await store.api("auth/config");
    store.localMode = !!cfg.local;
    store.user = cfg.user || "111";
  } catch {}
  if (sessionStorage.getItem("csrf")) {
    try {
      await store.renew();
      await store.refresh();
    } catch {}
  }
  ready.value = true;
  clockTimer = window.setInterval(() => {
    store.now = Date.now() + store.offset;
  }, 1000);
  window.addEventListener("keydown", onKeydown);
});

onUnmounted(() => {
  if (clockTimer) window.clearInterval(clockTimer);
  window.removeEventListener("keydown", onKeydown);
});
</script>

<template>
  <LoginView v-if="!store.token && ready" />
  <div v-else-if="store.token" class="shell">
    <aside class="sidebar">
      <div class="brand">
        <span class="brand-mark">Y</span>
        <span class="brand-text">Football</span>
      </div>
      <div class="brand-sub mono">OPS / 2027</div>

      <nav class="nav-list">
        <button
          v-for="item in navItems"
          v-show="store.visiblePage(item.key)"
          :key="item.key"
          class="nav-btn"
          :class="{ active: activeKey === item.key }"
          @click="go(item.key)"
        >
          <component :is="item.icon" />
          <span>{{ item.label }}</span>
          <ChevronRight v-if="activeKey === item.key" style="margin-left: auto" />
        </button>
      </nav>

      <div class="side-bottom">
        <button class="cmd-btn" @click="store.paletteOpen = true">
          <Command />
          <span>跳转</span>
          <span class="kbd mono">⌘K</span>
        </button>
      </div>
    </aside>

    <div class="main-col">
      <header class="topbar">
        <div class="row" style="gap: 10px">
          <span class="pill lime">● {{ store.localMode ? "LOCAL" : "PROD" }}</span>
          <span class="pill navy mono">CAT v{{ store.data.catalog_version || 0 }}</span>
          <span class="pill lavender mono">IDX {{ (store.localCards.count || 0).toLocaleString() }}</span>
          <span class="mono top-clock">{{ fmtTime(store.now) }}</span>
        </div>
        <div class="row" style="gap: 8px">
          <button class="sm icon ghost" title="刷新" @click="doRefresh"><RefreshCw /></button>
          <span class="pill violet mono">{{ store.user }}</span>
          <button class="sm icon ghost" title="退出" @click="doLogout"><LogOut /></button>
        </div>
      </header>

      <main class="content">
        <router-view />
      </main>
    </div>

    <el-dialog v-model="store.paletteOpen" title="⌘K 快速跳转" width="min(460px, 92vw)">
      <div class="grid" style="grid-template-columns: repeat(2, 1fr); gap: 8px">
        <button
          v-for="item in navItems"
          v-show="store.visiblePage(item.key)"
          :key="item.key"
          :class="{ lime: activeKey === item.key }"
          style="justify-content: flex-start"
          @click="go(item.key)"
        >
          <component :is="item.icon" />
          {{ item.label }}
        </button>
      </div>
    </el-dialog>

    <div v-if="store.busy" class="busy-toast mono">PROCESSING…</div>
  </div>
</template>

<style scoped>
.shell {
  display: flex;
  min-height: 100vh;
}
.sidebar {
  position: fixed;
  inset: 0 auto 0 0;
  width: 212px;
  background: var(--surface);
  border-right: 2px solid var(--navy);
  box-shadow: 3px 0 0 rgba(108, 62, 245, 0.14);
  padding: 20px 12px;
  display: flex;
  flex-direction: column;
  z-index: 20;
}
.brand {
  display: flex;
  align-items: center;
  gap: 8px;
  padding: 0 6px;
}
.brand-mark {
  display: inline-flex;
  align-items: center;
  justify-content: center;
  width: 30px;
  height: 30px;
  background: var(--navy);
  color: var(--lime);
  border: 2px solid var(--border);
  border-radius: 6px;
  font: italic 900 18px/1 var(--font-sans);
  transform: skew(-8deg);
  box-shadow: 2px 2px 0 var(--violet);
}
.brand-text {
  font: italic 900 22px/1 var(--font-sans);
  letter-spacing: -0.04em;
  color: var(--navy);
}
.brand-sub {
  font-size: 10px;
  font-weight: 700;
  letter-spacing: 0.14em;
  color: var(--violet);
  padding: 6px 8px 18px;
}
.nav-list {
  display: flex;
  flex-direction: column;
  gap: 4px;
  flex: 1;
}
.nav-btn {
  width: 100%;
  justify-content: flex-start;
  gap: 10px;
  padding: 9px 11px;
  border-color: transparent;
  background: transparent;
  font-size: 13px;
}
.nav-btn.active {
  background: var(--lime);
  border-color: var(--navy);
  color: var(--ink);
  box-shadow: 3px 3px 0 var(--navy);
}
.side-bottom {
  padding-top: 12px;
  border-top: 1.5px solid #e2e2da;
}
.cmd-btn {
  width: 100%;
  justify-content: flex-start;
  background: #f3f1ff;
  border-color: var(--navy);
  font-size: 12px;
}
.kbd {
  margin-left: auto;
  font-size: 10px;
  background: var(--navy);
  color: #fff;
  padding: 1px 5px;
  border-radius: 4px;
}
.main-col {
  margin-left: 212px;
  flex: 1;
  min-width: 0;
  display: flex;
  flex-direction: column;
}
.topbar {
  position: sticky;
  top: 0;
  z-index: 18;
  height: 54px;
  background: rgba(255, 255, 255, 0.94);
  backdrop-filter: blur(8px);
  border-bottom: 2px solid var(--navy);
  padding: 0 20px;
  display: flex;
  align-items: center;
  justify-content: space-between;
  gap: 12px;
}
.top-clock {
  font-size: 12px;
  font-weight: 700;
  color: var(--navy);
}
.content {
  padding: 20px;
  max-width: 1560px;
  width: 100%;
  margin: 0 auto;
  flex: 1;
}
.busy-toast {
  position: fixed;
  right: 18px;
  bottom: 18px;
  z-index: 5000;
  background: var(--navy);
  color: var(--lime);
  border: 2px solid var(--violet);
  box-shadow: 3px 3px 0 var(--violet);
  padding: 8px 14px;
  border-radius: 8px;
  font-size: 11px;
  font-weight: 800;
}
@media (max-width: 900px) {
  .sidebar {
    position: static;
    width: 100%;
    flex-direction: row;
    align-items: center;
    overflow-x: auto;
    padding: 8px;
    border-right: 0;
    border-bottom: 2px solid var(--navy);
  }
  .brand-sub,
  .side-bottom {
    display: none;
  }
  .nav-list {
    flex-direction: row;
  }
  .nav-btn {
    width: auto;
    padding: 6px 8px;
  }
  .main-col {
    margin-left: 0;
  }
  .shell {
    flex-direction: column;
  }
  .top-clock {
    display: none;
  }
}
</style>
