import { createApp } from "vue";
import { createPinia } from "pinia";
import { ElLoading, ElDialog, ElDrawer } from "element-plus";
import "element-plus/dist/index.css";
import "./style.css";
import { router } from "./app/router";
import App from "./App.vue";

const pinia = createPinia();
createApp(App)
  .use(pinia)
  .use(router)
  .use(ElLoading)
  .use(ElDialog)
  .use(ElDrawer)
  .mount("#app");
