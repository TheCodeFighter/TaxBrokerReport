import { afterEach, describe, expect, it, vi } from "vitest";

import { fileNameOf, saveFile, saveNoteKey } from "./saved_file";

const file = { blob: new Blob(["<xml/>"]), fileName: "Doh-KDVP_2025.xml" };

afterEach(() => {
  vi.unstubAllGlobals();
});

/** A page with a save dialog; returns what the dialog was asked and what was written. */
function stubPicker(answer: () => Promise<void>) {
  const written: Blob[] = [];
  const asked: { suggestedName: string }[] = [];

  vi.stubGlobal("window", {
    showSaveFilePicker: (options: { suggestedName: string }) => {
      asked.push(options);

      return answer().then(() => ({
        createWritable: () =>
          Promise.resolve({
            write: (blob: Blob) => {
              written.push(blob);

              return Promise.resolve();
            },
            close: () => Promise.resolve(),
          }),
      }));
    },
  });

  return { written, asked };
}

/** A page without a save dialog; returns the file names of the links the page clicks. */
function stubLinkSave(): string[] {
  const clicks: string[] = [];

  vi.stubGlobal("URL", { createObjectURL: () => "blob:x", revokeObjectURL: () => undefined });
  vi.stubGlobal("document", {
    body: { appendChild: () => undefined },
    createElement: () => {
      const link = {
        href: "",
        download: "",
        click: () => clicks.push(link.download),
        remove: () => undefined,
      };

      return link;
    },
  });

  return clicks;
}

describe("saveFile", () => {
  it("writes the file where the user picked it in the save dialog", async () => {
    const dialog = stubPicker(() => Promise.resolve());

    expect(await saveFile(file)).toBe("picked");
    expect(dialog.asked).toEqual([{ suggestedName: "Doh-KDVP_2025.xml" }]);
    expect(dialog.written).toEqual([file.blob]);
  });

  it("saves nothing when the user closes the save dialog", async () => {
    const clicks = stubLinkSave();
    const dialog = stubPicker(() => Promise.reject(new DOMException("closed", "AbortError")));

    expect(await saveFile(file)).toBe("cancelled");
    expect(dialog.written).toEqual([]);
    expect(clicks).toEqual([]);
  });

  it("saves through the link when the save dialog is refused", async () => {
    const clicks = stubLinkSave();

    stubPicker(() => Promise.reject(new DOMException("no click", "SecurityError")));

    expect(await saveFile(file)).toBe("downloaded");
    expect(clicks).toEqual(["Doh-KDVP_2025.xml"]);
  });

  it("saves through the link in a browser without a save dialog", async () => {
    const clicks = stubLinkSave();

    vi.stubGlobal("window", {});

    expect(await saveFile(file)).toBe("downloaded");
    expect(clicks).toEqual(["Doh-KDVP_2025.xml"]);
  });
});

describe("saveNoteKey", () => {
  it("names the note for each way of saving, and none for a closed dialog", () => {
    expect(saveNoteKey("picked")).toBe("fileSavedPicked");
    expect(saveNoteKey("downloaded")).toBe("fileSavedDownloads");
    expect(saveNoteKey("cancelled")).toBeUndefined();
  });
});

describe("fileNameOf", () => {
  it("takes the plain name from the Content-Disposition header", () => {
    const response = new Response("", { headers: { "Content-Disposition": 'attachment; filename="Doh-KDVP_2025.xml"' } });

    expect(fileNameOf(response, "fallback.xml")).toBe("Doh-KDVP_2025.xml");
  });

  it("uses the fallback when the header is missing", () => {
    expect(fileNameOf(new Response(""), "fallback.xml")).toBe("fallback.xml");
  });

  it("uses the fallback for a name with a slash or a space", () => {
    const response = new Response("", { headers: { "Content-Disposition": 'attachment; filename="../x y.xml"' } });

    expect(fileNameOf(response, "fallback.xml")).toBe("fallback.xml");
  });
});
