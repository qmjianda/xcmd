idf_component_register(
    SRCS "esp_idf.c"
         "../../../example/linux/demo/test/test.c"
         "../../../src/xcmd_arg.c"
         "../../../src/xcmd_printf.c"
         "../../../src/xcmd_io.c"
         "../../../src/xcmd_ext.c"
         "../../../src/xcmd_parser.c"
         "../../../src/xcmd_session.c"
         "../../../src/xcmd_key.c"
         "../../../src/xcmd_keymap.c"
         "../../../src/xcmd_utf8.c"
         "../../../src/xcmd_line_editor.c"
         "../../../src/xcmd_term.c"
         "../../../src/xcmd_term_ansi.c"
         "../../../src/xcmd_term_dumb.c"
         "../../../src/xcmd_cmd.c"
         "../../../src/xcmd_default_cmds.c"
    INCLUDE_DIRS "."
                 "../../../inc/"
                 "../../../example/linux/demo/test/")

# All core translation units must see the same xcmd_confg.h.
target_compile_definitions(${COMPONENT_LIB} PRIVATE
    XCMD_CONFG_FILE="xcmd_confg.h")
