export interface OvrSafe {
  l: number;
  t: number;
  r: number;
  b: number;
}

export interface SeriesMeta {
  art_mode?: "FULL_ART" | "COMPOSITE";
  layout_key?: string;
  ovr_safe: OvrSafe;
  show_pos: boolean;
  ink?: "white" | "black";
  effect?: "none" | "edge-glow" | "shimmer" | "holo";
  accent_theme?: string;
  reserved?: Record<string, any>;
}

export interface SeriesSpec {
  key: string;
  label: string;
  category: "active" | "history";
  source_kind: "local_index" | "admin_upload";
  history: boolean;
  academy_ok: boolean;
  default_meta: SeriesMeta;
  config?: SeriesMeta;
}

export const SERIES_KEYS = [
  "普通",
  "Moment",
  "Critical",
  "Time",
  "History",
  "Glory",
  "King",
] as const;

export const NON_NORMAL_SERIES = [
  "Moment",
  "Critical",
  "Time",
  "History",
  "Glory",
  "King",
] as const;

export const ACTIVE_SERIES = ["普通", "Moment", "Critical"] as const;
export const HISTORY_SERIES = ["Time", "History", "Glory", "King"] as const;

export const SAFE_PRESETS: Record<string, OvrSafe> = {
  league: { l: 0.13, t: 0.105, r: 0.335, b: 0.255 },
  doc29: { l: 0.055, t: 0.045, r: 0.3, b: 0.245 },
};

export const EFFECT_OPTIONS = ["none", "edge-glow", "shimmer", "holo"] as const;
export const THEME_OPTIONS = [
  "neutral",
  "lime-navy",
  "pink-violet",
  "indigo",
  "deep-purple",
  "navy-gold",
  "royal-holo",
] as const;

export function seriesBadgeClass(series?: string): string {
  switch (series) {
    case "Moment":
      return "lime";
    case "Critical":
      return "pink";
    case "Time":
      return "navy";
    case "History":
      return "lavender";
    case "Glory":
      return "peach";
    case "King":
      return "violet";
    default:
      return "muted";
  }
}

export function fmtTime(v?: string | number | Date): string {
  if (!v) return "—";
  const d = new Date(v);
  if (Number.isNaN(d.getTime())) return "—";
  return d.toLocaleString("zh-CN", {
    hour12: false,
    year: "numeric",
    month: "2-digit",
    day: "2-digit",
    hour: "2-digit",
    minute: "2-digit",
    second: "2-digit",
  });
}

export function fmtShortTime(v?: string | number | Date): string {
  if (!v) return "—";
  const d = new Date(v);
  if (Number.isNaN(d.getTime())) return "—";
  return d.toLocaleString("zh-CN", {
    hour12: false,
    month: "2-digit",
    day: "2-digit",
    hour: "2-digit",
    minute: "2-digit",
  });
}

export function fmtDuration(ms: number): string {
  if (ms <= 0 || Number.isNaN(ms)) return "0m";
  const s = Math.floor(ms / 1000);
  const d = Math.floor(s / 86400);
  const h = Math.floor((s % 86400) / 3600);
  const m = Math.floor((s % 3600) / 60);
  const parts: string[] = [];
  if (d) parts.push(`${d}d`);
  if (h) parts.push(`${h}h`);
  if (m || !parts.length) parts.push(`${m}m`);
  return parts.join(" ");
}

export function fmtBytes(n?: number): string {
  if (!n) return "0 B";
  if (n >= 1 << 30) return `${(n / (1 << 30)).toFixed(2)} GB`;
  if (n >= 1 << 20) return `${(n / (1 << 20)).toFixed(1)} MB`;
  if (n >= 1 << 10) return `${Math.ceil(n / (1 << 10))} KB`;
  return `${n} B`;
}

export function fmtPct(units: number): string {
  return (units / 1e5).toFixed(5) + "%";
}

export function parseProbUnits(raw: string): number | null {
  const s = raw.trim();
  if (!/^\d+(\.\d{1,5})?$/.test(s)) return null;
  const [intPart, frac = ""] = s.split(".");
  const val = Number(intPart) * 100000 + Number(frac.padEnd(5, "0"));
  if (!Number.isSafeInteger(val) || val < 1) return null;
  return val;
}

export function gcdBig(a: bigint, b: bigint): bigint {
  let x = a < 0n ? -a : a;
  let y = b < 0n ? -b : b;
  while (y !== 0n) {
    const t = x % y;
    x = y;
    y = t;
  }
  return x || 1n;
}

export function exactFractionPct(num: number, den: number): { approx: string; exact: string; reduced: string } {
  if (den <= 0) return { approx: "—", exact: "0/1", reduced: "0" };
  const pct = (num * 100) / den;
  const g = gcdBig(BigInt(num), BigInt(den));
  const rn = BigInt(num) / g;
  const rd = BigInt(den) / g;
  return {
    approx: `${pct.toFixed(5)}%`,
    exact: `${num}/${den}`,
    reduced: `${rn}/${rd}`,
  };
}

export function itemStatus(i: any, nowMs: number): string {
  const v = i?.Versions?.at(-1);
  if (i?.Disabled) return "已停用";
  if (!v) return "草稿";
  if (!["pools", "events"].includes(i.Kind)) return "已发布";
  if (i.Ended || nowMs >= Date.parse(v.End)) return "已结束";
  if (i.Paused) return "暂停";
  return nowMs >= Date.parse(v.Start)
    ? "开放中"
    : nowMs >= Date.parse(v.Notice)
      ? "预告"
      : "已排期";
}

export function statusPillClass(st: string): string {
  switch (st) {
    case "开放中":
      return "lime";
    case "预告":
      return "lavender";
    case "已排期":
      return "navy";
    case "暂停":
      return "peach";
    case "已发布":
      return "ok";
    case "草稿":
      return "pink";
    case "已停用":
    case "已结束":
    default:
      return "muted";
  }
}

export function decodeName(v?: string): string {
  if (!v) return "";
  try {
    return decodeURIComponent(v);
  } catch {
    return v;
  }
}

export function exportJSON(filename: string, content: any) {
  const url = URL.createObjectURL(
    new Blob([JSON.stringify(content, null, 2)], { type: "application/json" }),
  );
  const link = document.createElement("a");
  link.download = filename;
  link.href = url;
  link.click();
  URL.revokeObjectURL(url);
}
