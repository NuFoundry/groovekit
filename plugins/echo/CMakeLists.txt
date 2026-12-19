# Echo Delay: a stereo delay with tape and dub in it, played from an X/Y pad. Its bundle, state
# and id stay "Echo", so songs saved with it still find it.
gk_add_plugin(Echo
    NAME "Echo Delay"
    CODE Ech0
    BUNDLE_ID dev.groovekit.echo
    SOURCES
        Source/Delay.cpp
        Source/Parameters.cpp
        Source/PluginEditor.cpp
        Source/PluginProcessor.cpp
        Source/Presets.cpp)
