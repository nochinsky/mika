# Bundle the one speech detector that every mode requires. Its pin lives in
# src/speech_asset.h, where the app also reads it to verify the file at launch.
# Include after add_executable(mika).
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS src/speech_asset.h)
file(READ src/speech_asset.h speech_pin)
foreach(field IN ITEMS REVISION FILE SHA256)
    string(REGEX REPLACE ".*#define MIKA_VAD_${field} \"([^\"]+)\".*" "\\1" vad_${field} "${speech_pin}")
endforeach()
set(speech_payload "${CMAKE_BINARY_DIR}/_deps/speech/payload")
# Skipped when the verified file is already there; fails on any other content.
file(DOWNLOAD "https://huggingface.co/handy-computer/silero-vad-v6.2-gguf/resolve/${vad_REVISION}/${vad_FILE}"
    "${speech_payload}/${vad_FILE}"
    EXPECTED_HASH SHA256=${vad_SHA256} TLS_VERIFY ON TIMEOUT 120)
configure_file(licenses/silero-vad-LICENSE.txt "${speech_payload}/LICENSE.txt" COPYONLY)
add_custom_target(mika-speech-assets ALL
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "$<TARGET_FILE_DIR:mika>/speech"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${speech_payload}" "$<TARGET_FILE_DIR:mika>/speech"
    VERBATIM)
add_dependencies(mika mika-speech-assets)
install(DIRECTORY "${speech_payload}/" DESTINATION bin/speech)
