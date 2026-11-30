// Turns the Markdown of the user guide into the small tree that the Manual page shows. It is our
// own converter for the few Markdown forms the guide uses in the sections that the app shows
// (headings, paragraphs, lists, bold, italic, code and links), so the app needs no Markdown
// package. Anything else in a shown section is an error with its line number: the guide text,
// not the converter, is then changed.

/** A piece of text inside a paragraph, a list item or a heading. */
export type Inline =
  | string
  | { b: string }
  | { i: string }
  | { code: string }
  | { a: string; text: string };

/** A block of the Manual page. A heading has the level in `h` and the id of its anchor. */
export type Block =
  | { h: 2 | 3; id: string; text: Inline[] }
  | { p: Inline[] }
  | { ul: Inline[][] }
  | { ol: Inline[][] };

export interface ConvertOptions {
  /** The name of the Markdown file, for the error messages and the links to its headings. */
  fileName: string;
  /** The ids of the `##` headings whose sections the app shows, in the order of the file. */
  sectionIds: string[];
  /** The address of the folder of this language in the repository, with a final slash. */
  blobBase: string;
}

interface Heading {
  level: number;
  id: string;
  title: string;
  line: number;
}

/** An id for a heading: lower case, without accents, words joined by a hyphen. */
export function slug(title: string): string {
  return title
    .normalize("NFD")
    .replace(/[̀-ͯ]/g, "")
    .toLowerCase()
    .replace(/[^a-z0-9]+/g, "-")
    .replace(/^-+|-+$/g, "");
}

function fail(options: ConvertOptions, line: number, message: string): never {
  throw new Error(`${options.fileName}:${line}: ${message}`);
}

function readHeadings(lines: string[], options: ConvertOptions): Heading[] {
  const headings: Heading[] = [];
  const seen = new Set<string>();
  let inFence = false;

  lines.forEach((text, index) => {
    if (text.startsWith("```")) {
      inFence = !inFence;
      return;
    }

    const match = inFence ? null : /^(#{1,6})\s+(.+?)\s*$/.exec(text);

    if (match === null) {
      return;
    }

    const level = (match[1] ?? "").length;
    const title = match[2] ?? "";
    const id = slug(title);

    if (level >= 2) {
      if (seen.has(id)) {
        fail(options, index + 1, `two headings have the id ${id}`);
      }

      seen.add(id);
    }

    headings.push({ level, id, title, line: index + 1 });
  });

  return headings;
}

/** The id of a shown heading, or the address on GitHub that a relative link of the guide means. */
function linkTarget(
  target: string,
  options: ConvertOptions,
  allHeadings: Heading[],
  shownIds: Set<string>,
  line: number,
): string {
  if (target.startsWith("#")) {
    const id = target.slice(1);

    if (!allHeadings.some((heading) => heading.level >= 2 && heading.id === id)) {
      fail(options, line, `a link to an unknown heading: ${target}`);
    }

    // A shown heading is an in-page link (the id only, so the page can scroll without changing
    // the address); another heading of the same file is a link to that file on GitHub.
    return shownIds.has(id) ? id : `${options.blobBase}${options.fileName}${target}`;
  }

  if (/^[a-z_]+\.md(#[a-z0-9-]+)?$/.test(target)) {
    return `${options.blobBase}${target}`;
  }

  return fail(options, line, `a link that the app cannot show: ${target}`);
}

function parseInline(
  text: string,
  options: ConvertOptions,
  allHeadings: Heading[],
  shownIds: Set<string>,
  line: number,
): Inline[] {
  const result: Inline[] = [];
  let plain = "";
  let position = 0;

  const flush = (): void => {
    if (plain !== "") {
      result.push(plain);
      plain = "";
    }
  };

  while (position < text.length) {
    const rest = text.slice(position);
    const image = /^!\[[^\]]*\]\([^)]*\)/.exec(rest);
    const link = /^\[([^\]]+)\]\(([^)\s]+)\)/.exec(rest);
    const bold = /^\*\*([^*]+)\*\*/.exec(rest);
    const italic = /^\*([^*\s][^*]*)\*/.exec(rest);
    const code = /^`([^`]+)`/.exec(rest);

    if (image !== null) {
      position += image[0].length;
    } else if (link !== null) {
      flush();
      const target = link[2] ?? "";

      if (/^https?:|^mailto:/.test(target)) {
        fail(options, line, `a link to another address: ${target}`);
      }

      result.push({
        a: linkTarget(target, options, allHeadings, shownIds, line),
        text: link[1] ?? "",
      });
      position += link[0].length;
    } else if (bold !== null) {
      flush();
      result.push({ b: bold[1] ?? "" });
      position += bold[0].length;
    } else if (italic !== null) {
      flush();
      result.push({ i: italic[1] ?? "" });
      position += italic[0].length;
    } else if (code !== null) {
      flush();
      result.push({ code: code[1] ?? "" });
      position += code[0].length;
    } else if (rest.startsWith("<")) {
      fail(options, line, "raw HTML is not supported");
    } else {
      plain += rest.charAt(0);
      position += 1;
    }
  }

  flush();

  return result;
}

/**
 * Converts the chosen `##` sections of a guide file. An id that is not a `##` heading of the file
 * fails, so a renamed heading cannot silently drop a section from the app.
 */
export function convertManual(markdown: string, options: ConvertOptions): Block[] {
  const lines = markdown.split("\n");
  const headings = readHeadings(lines, options);
  const shownIds = new Set(options.sectionIds);

  for (const id of options.sectionIds) {
    if (!headings.some((heading) => heading.level === 2 && heading.id === id)) {
      throw new Error(`${options.fileName}: unknown section ${id}`);
    }
  }

  const blocks: Block[] = [];
  let shown = false;
  let paragraph: { text: string; line: number } | null = null;
  let list: { kind: "ul" | "ol"; items: Inline[][]; text: string[]; line: number } | null = null;

  const inline = (text: string, line: number): Inline[] =>
    parseInline(text, options, headings, shownIds, line);

  const endParagraph = (): void => {
    if (paragraph !== null) {
      const content = inline(paragraph.text, paragraph.line);

      if (content.length > 0) {
        blocks.push({ p: content });
      }

      paragraph = null;
    }
  };

  const endItem = (): void => {
    if (list !== null && list.text.length > 0) {
      list.items.push(inline(list.text.join(" "), list.line));
      list.text = [];
    }
  };

  const endList = (): void => {
    if (list !== null) {
      endItem();
      blocks.push(list.kind === "ul" ? { ul: list.items } : { ol: list.items });
      list = null;
    }
  };

  let inFence = false;

  lines.forEach((text, index) => {
    const line = index + 1;
    const heading = headings.find((candidate) => candidate.line === line);

    if (text.startsWith("```")) {
      inFence = !inFence;

      if (shown) {
        fail(options, line, "a code block is not supported");
      }

      return;
    }

    if (heading !== undefined && heading.level <= 2) {
      endParagraph();
      endList();
      shown = heading.level === 2 && shownIds.has(heading.id);

      if (shown) {
        blocks.push({ h: 2, id: heading.id, text: inline(heading.title, line) });
      }

      return;
    }

    if (!shown || inFence) {
      return;
    }

    if (heading !== undefined) {
      endParagraph();
      endList();
      blocks.push({ h: 3, id: heading.id, text: inline(heading.title, line) });
      return;
    }

    if (text.trim() === "") {
      endParagraph();
      endList();
      return;
    }

    if (text.startsWith("|")) {
      fail(options, line, "a table is not supported");
    }

    if (text.startsWith(">")) {
      fail(options, line, "a quotation is not supported");
    }

    if (/^\s{2,}(-|\d+\.)\s/.test(text) && list !== null) {
      fail(options, line, "a nested list is not supported");
    }

    const item = /^(-|\d+\.)\s+(.*)$/.exec(text);

    if (item !== null) {
      endParagraph();
      const kind = item[1] === "-" ? "ul" : "ol";

      if (list !== null && list.kind !== kind) {
        endList();
      }

      if (list === null) {
        list = { kind, items: [], text: [], line };
      } else {
        endItem();
      }

      list.text.push(item[2] ?? "");
      return;
    }

    if (list !== null) {
      list.text.push(text.trim());
      return;
    }

    if (paragraph === null) {
      paragraph = { text: text.trim(), line };
    } else {
      paragraph.text += ` ${text.trim()}`;
    }
  });

  endParagraph();
  endList();

  return blocks;
}
