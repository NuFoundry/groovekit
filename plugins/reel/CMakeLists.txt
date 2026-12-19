# Reel Flanger: the complex flanger, classic, through zero and endless, with a comb tuned to a note.
gk_add_plugin(Reel
    CODE Reel
    BUNDLE_ID dev.groovekit.reel
    PRODUCT "Reel Flanger"
    SOURCES
        Source/Flanger.cpp
        Source/Parameters.cpp
        Source/PluginEditor.cpp
        Source/PluginProcessor.cpp
        Source/Presets.cpp)
