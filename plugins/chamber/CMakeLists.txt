# Chamber Reverb: an algorithmic reverb from small rooms to endless washes, played from an X/Y pad.
# Its bundle, state and id stay "Chamber", so songs saved with it still find it.
gk_add_plugin(Chamber
    NAME "Chamber Reverb"
    CODE Chm8
    BUNDLE_ID dev.groovekit.chamber
    SOURCES
        Source/Parameters.cpp
        Source/PluginEditor.cpp
        Source/PluginProcessor.cpp
        Source/Presets.cpp
        Source/Reverb.cpp)
