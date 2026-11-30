import { describe, expect, it } from "vitest";

import { useSession } from "./support/session";

const GUIDE = "https://github.com/TheCodeFighter/TaxBrokerReport/blob/main/docs/user/";

describe("manual page", () => {
  const session = useSession();

  it("E15 shows the Slovenian guide, scrolls from the contents and links the full guides", async () => {
    const page = await session.context.newPage();

    await page.goto(`${session.server.origin}/#/manual`);
    await page.getByRole("heading", { name: "Navodila", level: 1 }).waitFor();

    // The old note is gone and a section of the guide is shown in Slovenian.
    expect(await page.getByText("Navodila bodo na voljo v eni od naslednjih različic.").count()).toBe(0);
    expect(await page.getByRole("heading", { name: "Vprašanja", level: 2 }).count()).toBe(1);

    // The ECB file steps are a section of their own, with the download address as text.
    expect(await page.getByRole("heading", { name: "Datoteka s tečaji ECB", level: 2 }).count()).toBe(1);
    expect(await page.getByText("https://data-api.ecb.europa.eu/service/data/EXR/D..EUR.SP00.A?").count()).toBe(1);

    // A contents entry scrolls to its section; the address stays #/manual and the section has the focus.
    const contentsLink = page.getByRole("navigation", { name: "Vsebina" }).getByRole("link", { name: "Rezultat" });

    // The link itself is the Manual page, so "open in a new tab" shows this page.
    expect(await contentsLink.getAttribute("href")).toBe("#/manual");

    await contentsLink.click();

    expect(page.url().endsWith("#/manual")).toBe(true);
    expect(await page.evaluate(() => document.activeElement?.id)).toBe("manual-rezultat");

    // The links at the end open the guides on GitHub in a new tab.
    const edavki = page.getByRole("link", { name: "Uvoz v eDavke" });

    expect(await edavki.getAttribute("href")).toBe(`${GUIDE}sl/edavki.md`);
    expect(await edavki.getAttribute("target")).toBe("_blank");
    expect(await edavki.getAttribute("rel")).toBe("noopener noreferrer");
    expect(await page.getByRole("link", { name: "Izvoz iz borze" }).getAttribute("href")).toBe(
      `${GUIDE}sl/izvoz_iz_borze.md`,
    );
    expect(await page.getByRole("link", { name: "Vsa navodila za uporabo" }).getAttribute("href")).toBe(
      `${GUIDE}sl/uporaba_aplikacije.md`,
    );

    // No picture on the page.
    expect(await page.locator("main img").count()).toBe(0);
  });

  it("E16 shows the English guide with English links", async () => {
    const page = await session.context.newPage();

    await page.goto(`${session.server.origin}/#/manual`);
    await page.getByRole("heading", { name: "Navodila", level: 1 }).waitFor();
    await page.getByRole("button", { name: "EN" }).click();
    await page.getByRole("heading", { name: "Manual", level: 1 }).waitFor();

    expect(await page.getByRole("heading", { name: "The questions", level: 2 }).count()).toBe(1);
    expect(await page.getByRole("heading", { name: "The ECB rate file", level: 2 }).count()).toBe(1);
    expect(await page.getByRole("link", { name: "Importing into eDavki" }).getAttribute("href")).toBe(
      `${GUIDE}en/edavki.md`,
    );
    expect(await page.getByRole("link", { name: "Broker export" }).getAttribute("href")).toBe(
      `${GUIDE}en/broker_export.md`,
    );
  });

  it("E17 opens the Manual page from the welcome page", async () => {
    const page = await session.context.newPage();

    await page.goto(`${session.server.origin}/#/`);
    await page.getByRole("heading", { name: "Tax Broker Report", level: 1 }).waitFor();
    await page.locator("main").getByRole("link", { name: "Navodila" }).click();

    await page.getByRole("heading", { name: "Navodila", level: 1 }).waitFor();

    expect(page.url().endsWith("#/manual")).toBe(true);
  });
});
