import { readFileSync } from "node:fs";
import { resolve } from "node:path";
import type { Plugin } from "vite";
import { convertManual, type Block } from "./manual";

/** The folder of the guide in the repository, as an address on GitHub. */
const GUIDE_ADDRESS = "https://github.com/TheCodeFighter/TaxBrokerReport/blob/main/docs/user/";

export type ManualLanguage = "sl" | "en";

/** What the Manual page needs for one language. */
export interface ManualLanguageData {
  blocks: Block[];
  /** The full addresses of the three guide files that the page links at its end. */
  links: { exportGuide: string; edavki: string; fullGuide: string };
}

export type ManualData = Record<ManualLanguage, ManualLanguageData>;

interface LanguageConfig {
  appFile: string;
  exportFile: string;
  /** The ids of the `##` headings that the app shows: how to use the app and read the result. */
  sectionIds: string[];
}

/**
 * Both languages have the same ten `##` sections; the app shows six of them (from the report steps
 * to privacy).
 */
export const manualConfig: Record<ManualLanguage, LanguageConfig> = {
  sl: {
    appFile: "uporaba_aplikacije.md",
    exportFile: "izvoz_iz_borze.md",
    sectionIds: [
      "porocilo-korak-za-korakom",
      "datoteka-s-tecaji-ecb",
      "vprasanja",
      "ko-je-porocilo-blokirano",
      "rezultat",
      "zasebnost",
    ],
  },
  en: {
    appFile: "app_usage.md",
    exportFile: "broker_export.md",
    sectionIds: [
      "run-a-report",
      "the-ecb-rate-file",
      "the-questions",
      "when-the-report-is-blocked",
      "reading-the-result",
      "privacy",
    ],
  },
};

/** Reads the guide files of `docsUserDir` (the `docs/user` folder) and converts the app parts. */
export function buildManualData(docsUserDir: string): ManualData {
  const data = {} as ManualData;

  for (const language of ["sl", "en"] as const) {
    const config = manualConfig[language];
    const base = `${GUIDE_ADDRESS}${language}/`;
    const markdown = readFileSync(resolve(docsUserDir, language, config.appFile), "utf8");

    data[language] = {
      blocks: convertManual(markdown, {
        fileName: config.appFile,
        sectionIds: config.sectionIds,
        blobBase: base,
      }),
      links: {
        exportGuide: `${base}${config.exportFile}`,
        edavki: `${base}edavki.md`,
        fullGuide: `${base}${config.appFile}`,
      },
    };
  }

  return data;
}

const VIRTUAL_ID = "virtual:manual";
const RESOLVED_ID = `\0${VIRTUAL_ID}`;

/** A Vite plugin: `import manual from "virtual:manual"` gives the data built from docs/user. */
export function manualPlugin(docsUserDir: string): Plugin {
  return {
    name: "taxbroker-manual",
    resolveId(id) {
      return id === VIRTUAL_ID ? RESOLVED_ID : null;
    },
    load(id) {
      if (id !== RESOLVED_ID) {
        return null;
      }

      for (const language of ["sl", "en"] as const) {
        this.addWatchFile(resolve(docsUserDir, language, manualConfig[language].appFile));
      }

      return `export default ${JSON.stringify(buildManualData(docsUserDir))};`;
    },
  };
}
