#pragma once

#include "model/Project.h"

#include <tracktion_engine/tracktion_engine.h>

namespace gk::effects
{

/** One parameter of a built-in effect, in GrooveKit's own names and units. */
struct ParamInfo
{
    const char* id;
    const char* unit;
    double min, max, defaultValue;
    const char* description;

    /** Where the value goes: a Tracktion automatable parameter, or a plain state property. */
    const char* tracktionParam = nullptr;
    const char* stateProperty = nullptr;

    /** Converts from GrooveKit units to the Tracktion parameter's units. */
    float (*toNative) (float) = nullptr;

    /** For a parameter that picks one of a few options: their names, the value being the index. */
    std::vector<const char*> choices = {};

    bool isAutomatable() const { return tracktionParam != nullptr; }
};

struct EffectInfo
{
    model::BuiltinEffectKind kind;
    const char* tracktionType;
    const char* description;
    std::vector<ParamInfo> params;

    /** Where a new one's mix starts: effects you mix in (reverb, delay) start below 1. */
    double defaultMix = 1.0;

    const ParamInfo* findParam (const std::string& id) const;
};

const std::vector<EffectInfo>& getEffectCatalogue();
const EffectInfo& getEffectInfo (model::BuiltinEffectKind);

/** The catalogue as JSON, for the CLI and agent tools. */
model::Json catalogueToJson();

/** A choice parameter's value from a name: one of its choices (any case), or, for a note
    parameter (choices "off" and the note values), any way of writing a note value
    (gkp::dsp::parseNote: "1/8.", "1/16T", "1/24", "1/8 dotted", "2 bars"). Throws if it isn't one. */
double choiceFromName (const ParamInfo&, const std::string& name);

/** Effect parameters given by name in commands ("note": "1/8.") turned into the index they are:
    in addEffect, addInsert and updateEffect commands for built-in effects (the effect's kind
    looked up in `document` for an update). Throws on names that aren't a choice. */
void resolveNamedParams (model::Json& commands, const model::Json& document);

/** What a delay's or reverb's times come to at a tempo, in ms (and their note values by name),
    for the agent to read back: {} for other effects. */
model::Json describeTimes (const model::BuiltinEffect&, double bpm, double beatsPerBar);

/** Creates and configures the Tracktion plugin for an effect. Throws on unknown or out-of-range parameters. */
tracktion::Plugin::Ptr createEffect (tracktion::Edit&, const model::BuiltinEffect&);

/** Sets an existing effect plugin's parameters and bypass from the model. Throws like createEffect. */
void applyParams (tracktion::Plugin&, const model::BuiltinEffect&);

/** The automatable parameter behind a GrooveKit parameter id. Throws if it doesn't exist or can't be automated. */
std::pair<tracktion::AutomatableParameter::Ptr, const ParamInfo*>
    findAutomatableParam (tracktion::Plugin&, model::BuiltinEffectKind, const std::string& paramId);

} // namespace gk::effects
