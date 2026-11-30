import { mkdir } from "node:fs/promises";
import { join } from "node:path";

import type { Locator, Page, PageScreenshotOptions } from "playwright-core";
import { describe, it } from "vitest";

import { manualFile } from "../support/files";
import { fillRunForm, openReportPage, pickWord, question, resultRegion, sendAnswer, typeInto } from "../support/report_page";
import { IBKR_FILE_NAMES, MANUAL_FILE_NAMES } from "../support/scenarios";
import { useSession } from "../support/session";

// The pictures of the user guide (docs/user/images/app_*.png), made from the synthetic manual files
// of the year 2022 in Slovenian. scripts/screenshots.sh runs this file; it is not a test of the app.

const FOLDER = process.env.TBR_SHOTS_DIR ?? "/workspace/runtime/screenshots";

async function shot(target: Page | Locator, name: string, options: PageScreenshotOptions = {}): Promise<void> {
  await mkdir(FOLDER, { recursive: true });
  await target.screenshot({ ...options, path: join(FOLDER, name) });
}

describe("screenshots of the user guide", () => {
  const session = useSession();

  it("takes the pictures of the report page, a question, the result and the Manual page", async () => {
    const page = await openReportPage(session.context, session.server);

    await page.setViewportSize({ width: 1100, height: 900 });

    const files = await Promise.all(MANUAL_FILE_NAMES.map((name) => manualFile(name)));
    const ibkrFiles = await Promise.all(IBKR_FILE_NAMES.map((name) => manualFile(name)));

    // The made-up taxpayer of tests/test_data/cli/taxpayer.json.
    await fillRunForm(page, {
      files,
      areaFiles: [{ title: "Interactive Brokers", files: ibkrFiles }],
      year: 2022,
      taxpayer: {
        "Ime in priimek": "Synthetic Taxpayer",
        Naslov: "Synthetic Street 1",
        "Poštna številka": "1000",
        Pošta: "Synthetic City",
        Kraj: "Synthetic City",
        "E-pošta": "taxpayer@example.com",
        Telefon: "+38600000000",
      },
    });
    await page.getByLabel("Datum rojstva").fill("1990-01-31");

    // The Chromium of the container shows a date field in the US order. For the picture the field
    // becomes a text field with the Slovenian order (a Slovenian browser shows the same).
    await page.getByLabel("Datum rojstva").evaluate((input: HTMLInputElement) => {
      input.type = "text";
      input.value = "31. 01. 1990";
      input.blur();
    });

    // The first picture is the filled form. A tall window and the whole page: an element picture of
    // a long form would show the fixed header in the middle. The header and the footer are fixed to
    // the window, so they are hidden except for the header at the top, which is wanted.
    await page.setViewportSize({ width: 1100, height: 2300 });
    await page.evaluate(() => window.scrollTo(0, 0));
    await page.locator("footer.footer").evaluate((footer) => {
      footer.style.visibility = "hidden";
    });

    // The server of the test keeps its folders below a temporary folder; the guide shows the usual
    // place of the file on Linux.
    await page.locator("text=/~\\/data\\/taxbroker\\/profile.json/").evaluate((element) => {
      element.textContent = (element.textContent ?? "").replace(
        /~\/data\/taxbroker\//,
        "~/.local/share/taxbroker/",
      );
    });
    await shot(page, "app_01_porocilo_obrazec.png", { fullPage: true });
    await page.locator("footer.footer").evaluate((footer) => {
      footer.style.visibility = "visible";
    });
    await page.setViewportSize({ width: 1100, height: 900 });

    await page.getByRole("button", { name: "Ustvari poročila" }).click();
    await resultRegion(page).waitFor();

    // The four questions of 2022 (tests/test_data/manual/README.md); the first is the picture of a question.
    const partlyBlocked = question(page, "Synthetic Partly Blocked Share (XX0000000104)");

    await shot(partlyBlocked, "app_02_vprasanje.png");
    await pickWord(partlyBlocked, "other_activity");
    await sendAnswer(partlyBlocked);

    const lossShare = question(page, "Synthetic Loss Share (XX0000000103)");

    await pickWord(lossShare, "no_other_activity");
    await sendAnswer(lossShare);

    const treaty = question(page, "Davčna pogodba: BR, 2022");

    await pickWord(treaty, "text");
    await typeInto(treaty, "Besedilo pogodbe (do 100 znakov)", "Article 10");
    await sendAnswer(treaty);

    const payer = question(page, "NVIDIA Corporation (US67066G1040)");

    await pickWord(payer, "0");
    await sendAnswer(payer);

    // The top of the result (the cards of the four forms), not the whole long list: a small file.
    // The header is fixed to the window, so it is hidden: it would show in the middle of the picture.
    await page.locator("header.header").evaluate((header) => {
      header.style.visibility = "hidden";
    });

    const box = await resultRegion(page).boundingBox();
    const scrollY = await page.evaluate(() => window.scrollY);

    if (box === null) {
      throw new Error("The result is not shown.");
    }

    await shot(page, "app_03_rezultat.png", {
      fullPage: true,
      // The box is relative to the window; the clip of a whole-page picture is relative to the page.
      clip: { x: box.x, y: box.y + scrollY, width: box.width, height: Math.min(box.height, 1000) },
    });

    await page.goto(`${session.server.origin}/#/manual`);
    await page.getByRole("heading", { name: "Navodila", level: 1 }).waitFor();
    await shot(page, "app_04_navodila.png");

    // The welcome page, for the README: a window tall enough for the whole warning, with the header
    // shown again (it was hidden for the result picture).
    await page.setViewportSize({ width: 1100, height: 1150 });
    await page.locator("header.header").evaluate((header) => {
      header.style.visibility = "visible";
    });
    await page.goto(`${session.server.origin}/#/`);
    await page.getByRole("heading", { name: "Tax Broker Report", level: 1 }).waitFor();
    await shot(page, "app_00_pozdravna_stran.png");
  });
});
