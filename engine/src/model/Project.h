#pragma once

#include "Project.generated.h"

#include <filesystem>

namespace gk::model
{

/** Ticks per quarter note for every position and duration in the model. */
inline constexpr int64_t ticksPerQuarter = 960;

inline constexpr const char* masterInsertId = "master";

int64_t ticksPerBar (const TimeSignature&);

/** The pattern's loop length: its explicit length, or the end of its last note rounded up to a whole bar. */
TickLength getPatternLength (const Pattern&, const TimeSignature&);

/** The end of the last clip, in ticks. */
Ticks getSongEnd (const Project&);

//==============================================================================
/** Brings a song document written by an older GrooveKit up to the current schema, in place:
    tracks become numbered lanes, audio clips play sampler channels that hold their file,
    settings and routing, sampler layers follow the keys played where the song sounds the same (4),
    and the lanes are rows (5). Returns whether it changed anything. Safe to run on any document. */
bool migrateProject (Json&);

/** A built-in effect's params as saved before one of its parameters changed (the delay's
    `sync` became `note`), brought up to date in place; for songs and the user's presets. True if
    anything changed. */
bool upgradeBuiltinParams (const std::string& kind, Json& params);

/** Whether a song still has built-in effect params from before they changed (the delay's
    `sync`): its history was recorded against them and can't be undone after the update. */
bool hasOldBuiltinParams (const Json&);

/** Parses and schema-checks a document. Throws ReadError. */
Project parseProject (const Json&);

/** Reads, migrates and schema-checks a song.json file. Throws ReadError or std::runtime_error. */
Project loadProject (const std::filesystem::path& songFile);

Json projectToJson (const Project&);
void saveProject (const Project&, const std::filesystem::path& songFile);

//==============================================================================
/** A problem the schema can't express: dangling references, duplicate ids, routing cycles. */
struct ValidationIssue
{
    std::string path;    // JSON pointer
    std::string message;
};

std::vector<ValidationIssue> validate (const Project&);

/** Throws std::runtime_error listing every issue, if there are any. */
void validateOrThrow (const Project&);

//==============================================================================
const Channel* findChannel (const Project&, const Id&);
const Pattern* findPattern (const Project&, const Id&);
/** A track's settings, or nullptr for a track that has the defaults. */
const PlaylistRow* findRow (const Project&, Row);
const Insert* findInsert (const Project&, const Id&);

const Id& getClipId (const Clip&);
Row getClipRow (const Clip&);
Ticks getClipStart (const Clip&);
TickLength getClipLength (const Clip&);
bool isClipMuted (const Clip&);

const Id& getEffectId (const Effect&);

/** The layer an audio clip on this channel plays: a sampler's first (a multi-sampler's: its
    master layer's first), or nullptr. */
const SamplerLayer* getClipLayer (const Channel&);

/** A multi-sampler's master layer: the one marked so, else the first; nullptr without layers. */
const StackLayer* getStackMaster (const StackInstrument&);

/** Every sample a channel plays: its sampler's layers, or every multi-sampler layer's. */
std::vector<const SamplerLayer*> getSampleLayers (const Channel&);

} // namespace gk::model
