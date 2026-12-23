set(EH_BOARD_ID "$ENV{EH_BOARD_ID}")
set(EH_PROJECT_DIR "$ENV{EH_PROJECT_DIR}")
if(EH_BOARD_ID STREQUAL "lilygo/t5s3-pro-lite")
    set(board t5)
elseif(EH_BOARD_ID STREQUAL "m5stack/papers3")
    set(board papers3)
elseif(EH_BOARD_ID STREQUAL "m5stack/paper-diy")
    set(board paperdiy)
else()
    message(FATAL_ERROR "Unsupported EH_BOARD_ID")
endif()
idf_component_register(
    SRCS "${EH_PROJECT_DIR}/main.c" "${EH_PROJECT_DIR}/scan.c"
         "${EH_PROJECT_DIR}/${board}.c" "${EH_PROJECT_DIR}/card.c"
    INCLUDE_DIRS "${EH_PROJECT_DIR}"
    REQUIRES eh_agent esp_lcd esp_timer esp_driver_gpio esp_driver_i2c esp_driver_sdspi fatfs sdmmc json
    EMBED_FILES "${EH_PROJECT_DIR}/black_clean.bin" "${EH_PROJECT_DIR}/movie.pmv")
target_compile_options(${COMPONENT_LIB} PRIVATE -O3)
if(board STREQUAL "papers3")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE PAPER_S3=1)
elseif(board STREQUAL "paperdiy")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE PAPER_DIY=1)
endif()
