// Paths arrive as the system writes them: with / on a Mac, with \ (and a drive) on Windows.

const separators = /[\\/]/;

/** The separator the path is written with. */
function separatorOf(path: string) {
  return !path.includes("/") && (path.includes("\\") || /^[A-Za-z]:/.test(path)) ? "\\" : "/";
}

/** The last part of a path: a file's name, or a folder's. */
export function leafName(path: string) {
  return path.split(separators).filter(Boolean).at(-1) ?? path;
}

/** The folder a file or folder is in. */
export function parentFolder(path: string) {
  const parent = path.replace(/[\\/]+[^\\/]+[\\/]*$/, "");
  if (parent === "") return path.startsWith("/") ? "/" : path;
  return /^[A-Za-z]:$/.test(parent) ? `${parent}\\` : parent;
}

/** A file or folder inside a folder. */
export function joinPath(folder: string, name: string) {
  return `${folder.replace(/[\\/]+$/, "")}${separatorOf(folder)}${name}`;
}

const homeFolder = /^(\/Users\/[^/]+|[A-Za-z]:\\Users\\[^\\]+)/;

/** The user's home folder at the start of a path, if it starts with one. */
export function homeOf(path: string | undefined) {
  return path?.match(homeFolder)?.[0];
}

/** The path as shown: with ~ for the user's home folder. */
export function shortHome(path: string) {
  return path.replace(homeFolder, "~");
}
