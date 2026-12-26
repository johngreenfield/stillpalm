idf_component_register(
    SRCS
        "main.cpp"
        "core/ahrs_filter.cpp"
        "core/level_monitor.cpp"
        "core/settings.cpp"
        "imu/imu_task.cpp"
        "audio/audio_feedback.cpp"
        "ui/level_ui.cpp"
    INCLUDE_DIRS
        "."
        "core"
)

target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_20)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra)
