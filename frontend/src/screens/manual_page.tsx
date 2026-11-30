import manual from "virtual:manual";

import { uiText, type Language } from "../i18n/ui_texts";
import { contentsOf, MANUAL_HREF, onSectionLinkClick, renderBlocks } from "./manual_blocks";

interface Props {
  language: Language;
}

/**
 * The Manual page: the essentials of the user guide (run a report, the questions, a blocked
 * report, the result, privacy), built into the app from docs/user. Everything else is a link to
 * the guide on GitHub. The contents links scroll; the address stays `#/manual`.
 */
export function ManualPage({ language }: Props) {
  const data = manual[language];
  const entries = contentsOf(data.blocks);

  return (
    <main class="screen manual">
      <h1 tabIndex={-1}>{uiText(language, "manualTitle")}</h1>
      <nav class="manual-contents" aria-label={uiText(language, "manualContents")}>
        <h2>{uiText(language, "manualContents")}</h2>
        <ul>
          {entries.map((entry) => (
            <li key={entry.id}>
              <a href={MANUAL_HREF} onClick={(event) => onSectionLinkClick(event, entry.id)}>
                {entry.text}
              </a>
            </li>
          ))}
        </ul>
      </nav>
      {renderBlocks(data.blocks)}
      <section class="manual-more">
        <h2>{uiText(language, "manualMoreTitle")}</h2>
        <p>{uiText(language, "manualMoreIntro")}</p>
        <ul>
          <li>
            <a href={data.links.exportGuide} target="_blank" rel="noopener noreferrer">
              {uiText(language, "manualExportGuide")}
            </a>
          </li>
          <li>
            <a href={data.links.edavki} target="_blank" rel="noopener noreferrer">
              {uiText(language, "manualEdavkiGuide")}
            </a>
          </li>
          <li>
            <a href={data.links.fullGuide} target="_blank" rel="noopener noreferrer">
              {uiText(language, "manualFullGuide")}
            </a>
          </li>
        </ul>
      </section>
    </main>
  );
}
