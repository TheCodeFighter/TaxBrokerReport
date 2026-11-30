import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { describe, expect, it } from "vitest";
import { convertManual, slug, type Block } from "./manual";
import { buildManualData, manualConfig } from "./manual_plugin";

const SL_BASE = "https://github.com/TheCodeFighter/TaxBrokerReport/blob/main/docs/user/sl/";

function convert(markdown: string, sectionIds: string[]): Block[] {
  return convertManual(markdown, { fileName: "test.md", sectionIds, blobBase: SL_BASE });
}

describe("slug", () => {
  it("lowers the case, drops accents and joins the words with a hyphen", () => {
    expect(slug("Izvoz iz Trade Republic")).toBe("izvoz-iz-trade-republic");
    expect(slug("Vprašanja")).toBe("vprasanja");
    expect(slug("Ko je poročilo blokirano")).toBe("ko-je-porocilo-blokirano");
    expect(slug("Doh-KDVP (dobiček)")).toBe("doh-kdvp-dobicek");
  });
});

describe("convertManual", () => {
  it("converts a heading and a paragraph with bold text", () => {
    const markdown = "## Izvoz iz Trade Republic\n\nOdprite **mobilno** aplikacijo.";

    expect(convert(markdown, ["izvoz-iz-trade-republic"])).toEqual([
      { h: 2, id: "izvoz-iz-trade-republic", text: ["Izvoz iz Trade Republic"] },
      { p: ["Odprite ", { b: "mobilno" }, " aplikacijo."] },
    ]);
  });

  it("converts an ordered list and an unordered list", () => {
    expect(convert("## A\n\n1. Ena\n2. Dve", ["a"])).toEqual([
      { h: 2, id: "a", text: ["A"] },
      { ol: [["Ena"], ["Dve"]] },
    ]);
    expect(convert("## A\n\n- a\n- b", ["a"])).toEqual([
      { h: 2, id: "a", text: ["A"] },
      { ul: [["a"], ["b"]] },
    ]);
  });

  it("joins the lines of one list item and of one paragraph with a space", () => {
    const markdown = "## A\n\n- prva\n  vrstica\n- druga\n\nBesedilo\nv dveh vrsticah.";

    expect(convert(markdown, ["a"])).toEqual([
      { h: 2, id: "a", text: ["A"] },
      { ul: [["prva vrstica"], ["druga"]] },
      { p: ["Besedilo v dveh vrsticah."] },
    ]);
  });

  it("converts code and italic text", () => {
    const markdown = "## A\n\nGlava se začne z `datetime,date` in *popisni list*.";

    expect(convert(markdown, ["a"])).toEqual([
      { h: 2, id: "a", text: ["A"] },
      { p: ["Glava se začne z ", { code: "datetime,date" }, " in ", { i: "popisni list" }, "."] },
    ]);
  });

  it("converts a level 3 heading inside a shown section", () => {
    expect(convert("## A\n\n### Podnaslov\n\nBesedilo.", ["a"])).toEqual([
      { h: 2, id: "a", text: ["A"] },
      { h: 3, id: "podnaslov", text: ["Podnaslov"] },
      { p: ["Besedilo."] },
    ]);
  });

  it("drops an image that is alone in its paragraph", () => {
    const markdown = "## A\n\n![Uvoz](../images/edavki_02_uvoz.png)\n\nBesedilo.";

    expect(convert(markdown, ["a"])).toEqual([
      { h: 2, id: "a", text: ["A"] },
      { p: ["Besedilo."] },
    ]);
  });

  it("leaves out a section that is not chosen, and a level 1 heading", () => {
    const markdown = "# Naslov\n\nUvod.\n\n## A\n\nPrvi.\n\n## B\n\nDrugi.";

    expect(convert(markdown, ["b"])).toEqual([
      { h: 2, id: "b", text: ["B"] },
      { p: ["Drugi."] },
    ]);
  });

  it("turns a link to another guide file into its GitHub address", () => {
    const markdown = "## A\n\nGlejte [eDavki](edavki.md#uvoz).";

    expect(convert(markdown, ["a"])).toEqual([
      { h: 2, id: "a", text: ["A"] },
      { p: ["Glejte ", { a: `${SL_BASE}edavki.md#uvoz`, text: "eDavki" }, "."] },
    ]);
  });

  it("makes a link to a shown heading an in-page link", () => {
    const markdown = "## A\n\nGlejte [vprašanja](#vprasanja).\n\n## Vprašanja\n\nBesedilo.";

    expect(convert(markdown, ["a", "vprasanja"])).toEqual([
      { h: 2, id: "a", text: ["A"] },
      { p: ["Glejte ", { a: "vprasanja", text: "vprašanja" }, "."] },
      { h: 2, id: "vprasanja", text: ["Vprašanja"] },
      { p: ["Besedilo."] },
    ]);
  });

  it("makes a link to a heading that the app does not show a GitHub link of the same file", () => {
    const markdown = "## A\n\nGlejte [vprašanja](#vprasanja).\n\n## Vprašanja\n\nBesedilo.";

    expect(convert(markdown, ["a"])).toEqual([
      { h: 2, id: "a", text: ["A"] },
      { p: ["Glejte ", { a: `${SL_BASE}test.md#vprasanja`, text: "vprašanja" }, "."] },
    ]);
  });
});

describe("convertManual errors", () => {
  it("fails for an id that is not a level 2 heading of the file", () => {
    expect(() => convert("## A\n\nBesedilo.", ["b"])).toThrow("test.md: unknown section b");
  });

  it("fails with the line number for a table", () => {
    expect(() => convert("## A\n\n| a | b |\n| - | - |", ["a"])).toThrow(
      "test.md:3: a table is not supported",
    );
  });

  it("fails with the line number for raw HTML", () => {
    expect(() => convert("## A\n\nBesedilo <b>krepko</b>.", ["a"])).toThrow(
      "test.md:3: raw HTML is not supported",
    );
  });

  it("fails with the line number for a link to another address", () => {
    expect(() => convert("## A\n\nGlejte [stran](https://example.com).", ["a"])).toThrow(
      "test.md:3: a link to another address: https://example.com",
    );
  });

  it("fails with the line number for a link to an unknown heading", () => {
    expect(() => convert("## A\n\nGlejte [stran](#ni-je).", ["a"])).toThrow(
      "test.md:3: a link to an unknown heading: #ni-je",
    );
  });

  it("fails with the line number for a link to a folder outside the guide", () => {
    expect(() => convert("## A\n\nGlejte [stran](../../README.md).", ["a"])).toThrow(
      "test.md:3: a link that the app cannot show: ../../README.md",
    );
  });

  it("fails for two headings with the same id", () => {
    expect(() => convert("## A\n\nPrvi.\n\n## A\n\nDrugi.", ["a"])).toThrow(
      "test.md:5: two headings have the id a",
    );
  });

  it("fails with the line number for a code block and a nested list", () => {
    expect(() => convert("## A\n\n```\nkoda\n```", ["a"])).toThrow(
      "test.md:3: a code block is not supported",
    );
    expect(() => convert("## A\n\n- a\n  - b", ["a"])).toThrow(
      "test.md:4: a nested list is not supported",
    );
  });
});

describe("the real guide files", () => {
  const docsUser = fileURLToPath(new URL("../../docs/user", import.meta.url));

  function headingCount(path: string): number {
    return readFileSync(`${docsUser}/${path}`, "utf8")
      .split("\n")
      .filter((line) => /^## /.test(line)).length;
  }

  it("have the same number of level 2 sections in Slovenian and English", () => {
    expect(headingCount("sl/uporaba_aplikacije.md")).toBe(headingCount("en/app_usage.md"));
    expect(headingCount("sl/izvoz_iz_borze.md")).toBe(headingCount("en/broker_export.md"));
    expect(headingCount("sl/edavki.md")).toBe(headingCount("en/edavki.md"));
  });

  it("convert for both languages with every configured section", () => {
    const data = buildManualData(docsUser);

    for (const language of ["sl", "en"] as const) {
      const ids = data[language].blocks.flatMap((block) => ("h" in block && block.h === 2 ? [block.id] : []));

      expect(ids).toEqual(manualConfig[language].sectionIds);
    }
  });

  it("have the guide addresses of the end links", () => {
    const data = buildManualData(docsUser);

    expect(data.sl.links).toEqual({
      exportGuide: `${SL_BASE}izvoz_iz_borze.md`,
      edavki: `${SL_BASE}edavki.md`,
      fullGuide: `${SL_BASE}uporaba_aplikacije.md`,
    });
    expect(data.en.links.edavki).toBe(
      "https://github.com/TheCodeFighter/TaxBrokerReport/blob/main/docs/user/en/edavki.md",
    );
  });
});
