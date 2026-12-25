import { createRouter, createWebHistory } from "vue-router";
import DashboardView from "../features/DashboardView.vue";
import CalendarView from "../features/CalendarView.vue";
import PlayersView from "../features/PlayersView.vue";
import PlayerEditorView from "../features/PlayerEditorView.vue";
import AssetsView from "../features/AssetsView.vue";
import PoolsView from "../features/PoolsView.vue";
import PoolEditorView from "../features/PoolEditorView.vue";
import EventsView from "../features/EventsView.vue";
import EventEditorView from "../features/EventEditorView.vue";
import UsersView from "../features/UsersView.vue";
import RulesView from "../features/RulesView.vue";
import SystemView from "../features/SystemView.vue";

export const router = createRouter({
  history: createWebHistory(),
  routes: [
    { path: "/", redirect: "/dashboard" },
    { path: "/dashboard", name: "dashboard", component: DashboardView },
    { path: "/calendar", name: "calendar", component: CalendarView },
    { path: "/players", name: "players", component: PlayersView },
    { path: "/players/:id/edit", name: "player-edit", component: PlayerEditorView },
    { path: "/assets", name: "assets", component: AssetsView },
    { path: "/pools", name: "pools", component: PoolsView },
    { path: "/pools/:id/edit", name: "pool-edit", component: PoolEditorView },
    { path: "/events", name: "events", component: EventsView },
    { path: "/events/:id/edit", name: "event-edit", component: EventEditorView },
    { path: "/users", name: "users", component: UsersView },
    { path: "/rules", name: "rules", component: RulesView },
    { path: "/system", name: "system", component: SystemView },
    { path: "/:pathMatch(.*)*", redirect: "/dashboard" },
  ],
});
