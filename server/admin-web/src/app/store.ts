import { defineStore } from "pinia";
import type { SeriesSpec, SeriesMeta } from "./series";

export const API_BASE = "/admin/api/v1";

let imgActive = 0;
const imgQueue: Array<() => void> = [];
function enqueueImg<T>(fn: () => Promise<T>): Promise<T> {
  return new Promise((resolve, reject) => {
    const run = () => {
      imgActive++;
      fn()
        .then(resolve, reject)
        .finally(() => {
          imgActive--;
          const next = imgQueue.shift();
          if (next) next();
        });
    };
    if (imgActive < 4) run();
    else imgQueue.push(run);
  });
}

export const useAppStore = defineStore("app", {
  state: () => ({
    token: "",
    user: "",
    localMode: false,
    data: {} as Record<string, any>,
    jobs: [] as any[],
    busy: false,
    offset: 0,
    now: Date.now(),
    images: {} as Record<string, string>,
    loadingImages: {} as Record<string, Promise<string> | undefined>,
    paletteOpen: false,
    onAuthLost: null as null | (() => void),
  }),
  getters: {
    rights(state): string[] {
      return state.data.rights || [];
    },
    rows(state): any[] {
      return Object.values(state.data.items || {});
    },
    cards(): any[] {
      return this.rows.filter(
        (i: any) => i.Kind === "players" && !i.Disabled && i.Versions?.length,
      );
    },
    schedule(): any[] {
      return this.rows
        .filter((i: any) => i.Versions?.length && ["pools", "events"].includes(i.Kind))
        .sort(
          (a: any, b: any) =>
            Date.parse(a.Versions.at(-1).Start) - Date.parse(b.Versions.at(-1).Start),
        );
    },
    normal(state): any[] {
      return state.data.normal || [];
    },
    seriesSpecs(state): SeriesSpec[] {
      return state.data.series?.items || [];
    },
    seriesCounts(state): Record<string, number> {
      return state.data.series_counts || {};
    },
    localCards(state): Record<string, any> {
      return state.data.local_cards || { count: 0, bytes: 0, folders: {} };
    },
    dict(state): any {
      return state.data.dict || { positions: [], roles: [], fields: {}, skills: [], traits: [], effects: {}, V: [], D: [], adjacent: {} };
    },
  },
  actions: {
    can(perm: string): boolean {
      return this.rights.includes(perm);
    },
    publishRight(kind: string): boolean {
      const map: Record<string, string> = {
        players: "player.commit",
        pools: "pool.publish",
        events: "event.publish",
        rules: "rules.publish",
      };
      return this.can(map[kind] || "");
    },
    visiblePage(k: string): boolean {
      if (k === "dashboard") return true;
      if (k === "system")
        return ["access.manage", "audit.read", "backup.read"].some((p) => this.can(p));
      if (k === "users") return this.can("support.read");
      if (k === "assets") return this.can("asset.write") || this.can("content.read");
      return this.can("content.read");
    },
    effectiveSeriesMeta(series?: string): SeriesMeta {
      const hit = this.seriesSpecs.find((s) => s.key === series);
      if (hit?.config) return hit.config;
      if (hit?.default_meta) return hit.default_meta;
      return {
        art_mode: "FULL_ART",
        layout_key: series === "普通" ? "league_full_art" : "doc29_full_art",
        ovr_safe:
          series === "普通"
            ? { l: 0.13, t: 0.105, r: 0.335, b: 0.255 }
            : { l: 0.055, t: 0.045, r: 0.3, b: 0.245 },
        show_pos: false,
        ink: "white",
        effect: "none",
        accent_theme: "neutral",
      };
    },
    setSession(x: any) {
      this.token = x.token;
      this.user = x.user;
      sessionStorage.setItem("csrf", x.csrf);
    },
    clearSession() {
      sessionStorage.removeItem("csrf");
      (Object.values(this.images) as string[]).forEach((u) => URL.revokeObjectURL(u));
      this.images = {};
      this.loadingImages = {};
      this.token = "";
      this.user = "";
      this.data = {};
      this.jobs = [];
    },
    async renew() {
      const res = await this.api("auth/refresh", {});
      this.setSession(res);
    },
    async api(
      path: string,
      body?: any,
      rev = 0,
      key: string = crypto.randomUUID(),
      retry = true,
    ): Promise<any> {
      const isFile = body instanceof File;
      const req = () =>
        fetch(`${API_BASE}/${path}`, {
          signal: AbortSignal.timeout(45000),
          method: body !== undefined ? "POST" : "GET",
          headers: {
            Authorization: this.token ? `Bearer ${this.token}` : "",
            "X-CSRF": sessionStorage.getItem("csrf") || "",
            "X-Idempotency-Key": key,
            "If-Match": String(rev),
            ...(isFile
              ? { "X-File-Name": encodeURIComponent(body.name) }
              : { "Content-Type": "application/json" }),
          },
          body: body !== undefined ? (isFile ? body : JSON.stringify(body)) : undefined,
        });
      let r: Response;
      try {
        r = await req();
      } catch (e) {
        if (path.startsWith("auth/") || path === "support") throw e;
        if (
          body !== undefined &&
          /\/(publish|draft|end|pause|resume|reschedule|extend|disable)$/.test(path)
        ) {
          try {
            const receipt = await fetch(`${API_BASE}/receipts/${key}`, {
              headers: { Authorization: `Bearer ${this.token}` },
              signal: AbortSignal.timeout(10000),
            });
            if (receipt.ok) return await receipt.json();
          } catch {}
        }
        r = await req();
      }
      const data = await r.json().catch(() => ({}));
      if (!r.ok) {
        if (r.status === 401 && retry && this.token && !path.startsWith("auth/")) {
          await this.renew();
          return this.api(path, body, rev, key, false);
        }
        if (r.status === 401 && path === "auth/refresh") {
          this.clearSession();
          this.onAuthLost?.();
        }
        const err: any = new Error(data.error || `HTTP ${r.status}`);
        err.status = r.status;
        throw err;
      }
      return data;
    },
    async refresh() {
      const a = await this.api("dashboard");
      for (const old of this.rows) {
        const fresh = a.items?.[old.ID];
        if (
          fresh &&
          !old.Brief &&
          fresh.Edit === old.Edit &&
          fresh.Control === old.Control
        ) {
          a.items[old.ID] = old;
        }
      }
      this.data = a;
      this.offset = Date.parse(a.now) - Date.now();
      this.now = Date.parse(a.now);
      if (this.can("asset.write")) {
        this.jobs = await this.api("imports");
      }
    },
    async hydrate(item: any) {
      if (!item) return null;
      if (!item.Brief) return item;
      const full = await this.api(`${item.Kind}/${item.ID}`);
      Object.assign(item, full, { Brief: false });
      return item;
    },
    async loadImage(assetId: string, w = 360): Promise<string> {
      if (!assetId || !this.token || /^[a-f0-9]{64}$/i.test(assetId)) return "";
      const cacheKey = `${assetId}:${w}`;
      if (this.images[cacheKey]) return this.images[cacheKey];
      const existing = this.loadingImages[cacheKey];
      if (existing) return existing;
      const token = this.token;
      const p = enqueueImg(async () => {
        try {
          const r = await fetch(`${API_BASE}/assets/${assetId}?w=${w}`, {
            headers: { Authorization: `Bearer ${token}` },
          });
          if (!r.ok) return "";
          const url = URL.createObjectURL(await r.blob());
          if (token === this.token) {
            this.images[cacheKey] = url;
            return url;
          }
          URL.revokeObjectURL(url);
          return "";
        } catch {
          return "";
        } finally {
          delete this.loadingImages[cacheKey];
        }
      });
      this.loadingImages[cacheKey] = p;
      return p;
    },
    getImage(assetId?: string, w = 360): string {
      if (!assetId) return "";
      return (
        this.images[`${assetId}:${w}`] ||
        this.images[`${assetId}:360`] ||
        this.images[`${assetId}:180`] ||
        ""
      );
    },
    async uploadFile(
      file: File,
      opts: { purpose: string; series?: string; batch: string; layoutKey?: string; seriesMeta?: SeriesMeta },
    ) {
      if (file.size > 16 * 1024 * 1024) throw Error("单文件超过 16 MB");
      const sha = Array.from(
        new Uint8Array(await crypto.subtle.digest("SHA-256", await file.arrayBuffer())),
        (n) => n.toString(16).padStart(2, "0"),
      ).join("");
      const u = await this.api("assets", {
        Name: file.name,
        Bytes: file.size,
        SHA: sha,
        Purpose: opts.purpose,
        Series: opts.purpose === "card" ? opts.series || "Moment" : "",
        Batch: opts.batch,
        LayoutKey: opts.layoutKey || "",
        SeriesMeta: opts.seriesMeta,
      });
      const r = await fetch(u.put_url, {
        method: "PUT",
        body: file,
        credentials: "omit",
      });
      if (!r.ok) throw Error("暂存上传失败");
      await this.api(`uploads/${u.upload_id}/complete`, {});
      return this.trackUpload(u.upload_id);
    },
    async trackUpload(uploadId: string) {
      for (let n = 0; n < 180; n++) {
        const j = await this.api(`uploads/${uploadId}`);
        if (j.Status === "READY") return j;
        if (j.Status === "FAILED") throw Error(j.Error || "转码失败");
        await new Promise((r) => setTimeout(r, 450));
      }
      throw Error("转码排队超时");
    },
    async login(user: string, password: string) {
      const a = await this.api("auth/login", { User: user, Password: password });
      this.setSession(a);
      await this.refresh();
    },
    async logout() {
      try {
        await this.api("auth/logout", {});
      } catch {}
      this.clearSession();
    },
  },
});
