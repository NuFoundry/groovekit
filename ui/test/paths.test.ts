import { describe, expect, it } from "vitest";
import { homeOf, joinPath, leafName, parentFolder, shortHome } from "../src/lib/paths";

describe("paths as a Mac writes them", () => {
  it("takes them apart and puts them together", () => {
    expect(leafName("/Users/you/Music/GrooveKit/Song")).toBe("Song");
    expect(leafName("/Users/you/Music/GrooveKit/Song/")).toBe("Song");
    expect(parentFolder("/Users/you/Music/GrooveKit/Song")).toBe("/Users/you/Music/GrooveKit");
    expect(parentFolder("/Song")).toBe("/");
    expect(joinPath("/Users/you/Music/", "Song")).toBe("/Users/you/Music/Song");
  });

  it("shortens the home folder", () => {
    expect(shortHome("/Users/you/Music")).toBe("~/Music");
    expect(homeOf("/Users/you/Music")).toBe("/Users/you");
  });
});

describe("paths as Windows writes them", () => {
  it("takes them apart and puts them together", () => {
    expect(leafName("C:\\Users\\you\\Music\\GrooveKit\\Song")).toBe("Song");
    expect(leafName("C:\\Users\\you\\Music\\kick.wav")).toBe("kick.wav");
    expect(parentFolder("C:\\Users\\you\\Music\\Song")).toBe("C:\\Users\\you\\Music");
    expect(parentFolder("C:\\Song")).toBe("C:\\");
    expect(joinPath("C:\\Users\\you\\Music", "Song")).toBe("C:\\Users\\you\\Music\\Song");
    expect(joinPath("C:\\", "Song")).toBe("C:\\Song");
  });

  it("shortens the home folder", () => {
    expect(shortHome("C:\\Users\\you\\Music")).toBe("~\\Music");
    expect(homeOf("C:\\Users\\you\\Music")).toBe("C:\\Users\\you");
  });
});
