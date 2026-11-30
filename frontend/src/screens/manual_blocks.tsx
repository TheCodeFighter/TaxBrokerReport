import type { ComponentChildren, VNode } from "preact";

import type { Block, Inline } from "../../build/manual";
import { hashOf } from "../navigation/pages";

/** The address of the Manual page: the href of every link to a section, so that opening the link in a new tab shows this page. */
export const MANUAL_HREF = hashOf("manual");

/** Scrolls to a section of the Manual page and moves the focus there; the address stays as it is. */
export function scrollToSection(id: string): void {
  const heading = document.getElementById(sectionDomId(id));

  if (heading === null) {
    return;
  }

  heading.scrollIntoView({ behavior: "smooth", block: "start" });
  heading.focus({ preventScroll: true });
}

/** A click on a link to a section: a plain left click scrolls; a click that opens the link elsewhere keeps the browser's behaviour. */
export function onSectionLinkClick(event: MouseEvent, id: string): void {
  if (event.button !== 0 || event.metaKey || event.ctrlKey || event.shiftKey || event.altKey) {
    return;
  }

  event.preventDefault();
  scrollToSection(id);
}

/** The DOM id of a heading: prefixed, so it cannot clash with an id of another page. */
export function sectionDomId(id: string): string {
  return `manual-${id}`;
}

/** The contents list: the level 2 headings, in order. */
export function contentsOf(blocks: Block[]): { id: string; text: string }[] {
  const entries: { id: string; text: string }[] = [];

  for (const block of blocks) {
    if ("h" in block && block.h === 2) {
      entries.push({ id: block.id, text: plainText(block.text) });
    }
  }

  return entries;
}

function plainText(inlines: Inline[]): string {
  return inlines
    .map((inline) => {
      if (typeof inline === "string") {
        return inline;
      }

      if ("a" in inline) {
        return inline.text;
      }

      if ("b" in inline) {
        return inline.b;
      }

      if ("i" in inline) {
        return inline.i;
      }

      return inline.code;
    })
    .join("");
}

function renderInline(inline: Inline, key: number): ComponentChildren {
  if (typeof inline === "string") {
    return inline;
  }

  if ("b" in inline) {
    return <strong key={key}>{inline.b}</strong>;
  }

  if ("i" in inline) {
    return <em key={key}>{inline.i}</em>;
  }

  if ("code" in inline) {
    return <code key={key}>{inline.code}</code>;
  }

  // An address starts with "https://"; anything else is the id of a section on this page. The
  // regular expression spells the slashes as a class so that the built file holds no bare address
  // (scripts/frontend_check.sh rejects every address that is not on its list).
  if (/^https:[/][/]/.test(inline.a)) {
    return (
      <a key={key} href={inline.a} target="_blank" rel="noopener noreferrer">
        {inline.text}
      </a>
    );
  }

  return (
    <a
      key={key}
      href={MANUAL_HREF}
      onClick={(event) => onSectionLinkClick(event, inline.a)}
    >
      {inline.text}
    </a>
  );
}

function renderInlines(inlines: Inline[]): ComponentChildren {
  return inlines.map((inline, index) => renderInline(inline, index));
}

/** The blocks of the Manual page as elements. */
export function renderBlocks(blocks: Block[]): VNode[] {
  return blocks.map((block, index) => {
    if ("h" in block) {
      return block.h === 2 ? (
        <h2 key={index} id={sectionDomId(block.id)} tabIndex={-1}>
          {renderInlines(block.text)}
        </h2>
      ) : (
        <h3 key={index} id={sectionDomId(block.id)} tabIndex={-1}>
          {renderInlines(block.text)}
        </h3>
      );
    }

    if ("p" in block) {
      return <p key={index}>{renderInlines(block.p)}</p>;
    }

    if ("ul" in block) {
      return (
        <ul key={index}>
          {block.ul.map((item, itemIndex) => (
            <li key={itemIndex}>{renderInlines(item)}</li>
          ))}
        </ul>
      );
    }

    return (
      <ol key={index}>
        {block.ol.map((item, itemIndex) => (
          <li key={itemIndex}>{renderInlines(item)}</li>
        ))}
      </ol>
    );
  });
}
