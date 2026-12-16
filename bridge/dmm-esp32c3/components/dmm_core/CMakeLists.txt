# Portable core (decoders, DMM1 line, request parser). Also built on the
# host by test/Makefile.
idf_component_register(SRCS "dmm_decode.c" "dmm_unit.c" "dmm_line.c"
                       INCLUDE_DIRS "include")
