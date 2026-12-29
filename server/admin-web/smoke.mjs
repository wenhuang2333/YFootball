import { chromium } from "playwright-core";
import { createServer } from "vite";
import fs from "node:fs";
import path from "node:path";

const shotDir = process.env.SHOT_DIR || "";
if (shotDir) fs.mkdirSync(shotDir, { recursive: true });
const shot = async (page, name) => {
  if (shotDir) {
    await page.screenshot({ path: path.join(shotDir, name), fullPage: false });
  }
};

const server = await createServer({
  server: { host: "127.0.0.1", port: 5192, strictPort: true },
});
await server.listen();
let browser;
try {
  const launchOpts = { headless: true };
  if (fs.existsSync("/Applications/Google Chrome.app")) launchOpts.channel = "chrome";
  else if (fs.existsSync("/Applications/Microsoft Edge.app")) launchOpts.channel = "msedge";
  browser = await chromium.launch(launchOpts);
  const page = await browser.newPage({ viewport: { width: 1440, height: 900 } });
  page.setDefaultTimeout(15000);
  const errors = [];
  const badResp = [];
  page.on("response", async (r) => {
    if (r.status() >= 400 && !r.url().includes("/auth/refresh")) {
      badResp.push(`${r.status()} ${r.url()} ${(await r.text().catch(() => "")).slice(0, 100)}`);
    }
  });
  page.on("pageerror", (e) => errors.push(String(e)));

  await page.goto("http://127.0.0.1:5192");
  await page.locator("input[type=password]").waitFor();
  await shot(page, "01-login.png");
  await page.locator("input[type=password]").fill(process.env.ADMIN_PASSWORD || "111");
  await page.getByRole("button", { name: /登录/ }).click();
  await page.getByText("已发布球员").waitFor();
  await page.waitForTimeout(300);
  await shot(page, "02-dashboard.png");

  // Assets page: verify 7-series slots + local card keys without media downloads
  await page.locator("aside").getByText("素材库").click();
  await page.locator(".gal-card").first().waitFor({ timeout: 20000 });
  await page.locator(".gal-card .gal-thumb").filter({hasText: /[a-f0-9]{10}/}).first().waitFor();
  await page.waitForTimeout(600);
  await shot(page, "03-assets.png");

  // Inspector uses an index reference on the admin site
  await page.locator(".gal-card").first().click();
  await page.locator(".cp-stage .cp-empty").filter({hasText:"本地卡面"}).first().waitFor();
  await page.waitForTimeout(400);
  await shot(page, "04-inspector.png");
  await page.keyboard.press("Escape");
  await page.waitForTimeout(250);

  // Switch to reserved non-normal slot (King)
  await page.locator(".slot-card.series-King").click();
  await page.locator(".gal-empty").getByText("客户端暂无此系列卡面", { exact: true }).waitFor();
  await shot(page, "05-reserved-king.png");

  // Players 3-column workbench
  await page.locator("aside").getByText("球员管理").click();
  await page.getByRole("button", { name: /新建目标卡/ }).click();
  await page.getByText("保存并试算").waitFor();
  await page.waitForTimeout(200);
  await shot(page, "06-player-editor.png");

  // Pools 3-column workbench
  await page.locator("aside").getByText("卡池管理").click();
  await page.getByRole("button", { name: /新建卡池/ }).click();
  await page.getByText("PLAYER DISCLOSURE").waitFor();
  await page.waitForTimeout(200);
  await shot(page, "07-pool-editor.png");

  // Events 3-column workbench
  await page.locator("aside").getByText("活动管理").click();
  await page.getByRole("button", { name: /新建活动/ }).click();
  await page.getByText("PROGRESSION SIM").waitFor();
  await page.waitForTimeout(200);
  await shot(page, "08-event-editor.png");

  if (errors.length) throw Error("Page errors: " + errors.join(" | "));
  if (badResp.length) console.log("HTTP >=400:", badResp);
  console.log("UI smoke passed");
} finally {
  await browser?.close();
  await server.close();
}
