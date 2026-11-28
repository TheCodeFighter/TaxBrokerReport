/** A file from the server that the user can save: the content and the name the server gave it. */
export interface SavedFile {
  blob: Blob;
  fileName: string;
}

/** The file name of `attachment; filename="taxbroker-support-2024.json"`, or the fallback name. */
export function fileNameOf(response: Response, fallback: string): string {
  const header = response.headers.get("Content-Disposition") ?? "";
  const match = /filename="([A-Za-z0-9._-]+)"/.exec(header);

  return match?.[1] ?? fallback;
}

/** How a save ended: in a folder the user picked, in the browser's download folder, or not at all. */
export type SaveResult = "picked" | "downloaded" | "cancelled";

/** The part of the browser's save dialog (Chromium) that the page uses. */
interface SaveFileHandle {
  createWritable: () => Promise<{ write: (blob: Blob) => Promise<void>; close: () => Promise<void> }>;
}

type SaveFilePicker = (options: { suggestedName: string }) => Promise<SaveFileHandle>;

/**
 * Saves the file. A browser with a save dialog (Chromium) asks where to put it, which also shows
 * the user that it is saved: an app window has no toolbar with a download list. Any other
 * browser, or a dialog that is refused, saves through a temporary link into its download folder.
 */
export async function saveFile(file: SavedFile): Promise<SaveResult> {
  const picker = (window as unknown as { showSaveFilePicker?: SaveFilePicker }).showSaveFilePicker;

  if (picker !== undefined) {
    let handle: SaveFileHandle | undefined;

    try {
      handle = await picker.call(window, { suggestedName: file.fileName });
    } catch (caught) {
      // The user closed the dialog: nothing is saved and nothing is wrong.
      if (caught instanceof DOMException && caught.name === "AbortError") {
        return "cancelled";
      }
      // Any other refusal (no click any more, a policy): the link below still saves the file.
    }

    if (handle !== undefined) {
      const writable = await handle.createWritable();

      await writable.write(file.blob);
      await writable.close();

      return "picked";
    }
  }

  saveThroughLink(file);

  return "downloaded";
}

/** The text key of the note that tells where a save went; nothing for a closed dialog. */
export function saveNoteKey(result: SaveResult): "fileSavedPicked" | "fileSavedDownloads" | undefined {
  if (result === "picked") {
    return "fileSavedPicked";
  }

  return result === "downloaded" ? "fileSavedDownloads" : undefined;
}

/** Saves through a temporary link: the browser puts the file in its download folder. */
function saveThroughLink(file: SavedFile): void {
  const url = URL.createObjectURL(file.blob);
  const link = document.createElement("a");

  link.href = url;
  link.download = file.fileName;
  document.body.appendChild(link);
  link.click();
  link.remove();
  // Later, so a browser that starts the download after the click still finds the file.
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}
