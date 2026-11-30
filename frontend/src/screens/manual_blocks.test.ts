import { afterEach, describe, expect, it, vi } from "vitest";

import type { VNode } from "preact";

import type { Block } from "../../build/manual";
import { contentsOf, MANUAL_HREF, onSectionLinkClick, renderBlocks, sectionDomId } from "./manual_blocks";

describe("contentsOf", () => {
  it("lists the level 2 headings with their text and skips the others", () => {
    const blocks: Block[] = [
      { h: 2, id: "a", text: ["A"] },
      { h: 3, id: "under-a", text: ["Under A"] },
      { p: ["Text."] },
      { h: 2, id: "b", text: ["B ", { b: "bold" }] },
    ];

    expect(contentsOf(blocks)).toEqual([
      { id: "a", text: "A" },
      { id: "b", text: "B bold" },
    ]);
  });
});

describe("renderBlocks", () => {
  it("renders one heading with its prefixed id for one block", () => {
    const blocks: Block[] = [{ h: 2, id: "a", text: ["A"] }];

    const elements = renderBlocks(blocks);

    expect(elements).toHaveLength(1);
    expect(elements[0]?.type).toBe("h2");
    const props = elements[0]?.props as unknown as { id: string };

    expect(props.id).toBe("manual-a");
    expect(sectionDomId("a")).toBe("manual-a");
  });

  it("renders an https link in a new tab and a section link to the Manual page", () => {
    const blocks: Block[] = [
      {
        p: [
          { a: "https://github.com/TheCodeFighter/TaxBrokerReport", text: "GitHub" },
          { a: "rezultat", text: "Rezultat" },
        ],
      },
    ];

    const paragraph = renderBlocks(blocks)[0];
    const children = (paragraph?.props as unknown as { children: VNode[] }).children;

    expect(children).toHaveLength(2);
    expect(children[0]?.type).toBe("a");
    expect(children[0]?.props).toMatchObject({
      href: "https://github.com/TheCodeFighter/TaxBrokerReport",
      target: "_blank",
      rel: "noopener noreferrer",
    });
    expect(children[1]?.type).toBe("a");
    expect(children[1]?.props).toMatchObject({ href: "#/manual" });
    expect(children[1]?.props).not.toHaveProperty("target");
  });

  it("renders a paragraph, a list and an ordered list in order", () => {
    const blocks: Block[] = [
      { p: ["Text."] },
      { ul: [["a"], ["b"]] },
      { ol: [["one"], ["two"]] },
    ];

    const elements = renderBlocks(blocks);

    expect(elements.map((element) => element.type)).toEqual(["p", "ul", "ol"]);
  });
});

describe("onSectionLinkClick", () => {
  /** A click that records whether the browser's own action was stopped. */
  function click(fields: Partial<MouseEvent>): { event: MouseEvent; stopped: () => boolean } {
    let stopped = false;
    const event = { button: 0, metaKey: false, ctrlKey: false, shiftKey: false, altKey: false, ...fields } as MouseEvent;

    event.preventDefault = () => {
      stopped = true;
    };

    return { event, stopped: () => stopped };
  }

  afterEach(() => {
    vi.unstubAllGlobals();
  });

  it("stops the browser's own action and scrolls to the section on a plain left click", () => {
    const heading = { scrollIntoView: vi.fn(), focus: vi.fn() };
    const getElementById = vi.fn().mockReturnValue(heading);

    vi.stubGlobal("document", { getElementById });

    const plainClick = click({});

    onSectionLinkClick(plainClick.event, "rezultat");

    expect(plainClick.stopped()).toBe(true);
    expect(getElementById).toHaveBeenCalledWith("manual-rezultat");
    expect(heading.scrollIntoView).toHaveBeenCalledWith({ behavior: "smooth", block: "start" });
    expect(heading.focus).toHaveBeenCalledWith({ preventScroll: true });
  });

  it("does nothing more on a plain left click when the section is not on the page", () => {
    vi.stubGlobal("document", { getElementById: vi.fn().mockReturnValue(null) });

    const plainClick = click({});

    onSectionLinkClick(plainClick.event, "missing");

    expect(plainClick.stopped()).toBe(true);
  });

  it("leaves a click with the Ctrl key to the browser, so the link opens in a new tab", () => {
    const ctrlClick = click({ ctrlKey: true });

    onSectionLinkClick(ctrlClick.event, "a");

    expect(ctrlClick.stopped()).toBe(false);
  });

  it("leaves a middle button click to the browser", () => {
    const middleClick = click({ button: 1 });

    onSectionLinkClick(middleClick.event, "a");

    expect(middleClick.stopped()).toBe(false);
  });

  it("uses #/manual as the address of every section link", () => {
    expect(MANUAL_HREF).toBe("#/manual");
  });
});
