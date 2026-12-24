# Add the walking graph stages to the same archive as the routing engine.
# The full data tools require additional database and GIS libraries.
set(lua_dir "${VALHALLA_SOURCE_DIR}/third_party/lua/src")
file(GLOB lua_sources "${lua_dir}/*.c")
list(FILTER lua_sources EXCLUDE REGEX "/(lua|luac|linit|loslib|liolib|loadlib|ldblib)[.]c$")
file(READ "${lua_dir}/linit.c" init)
string(REGEX REPLACE "[^\n]*luaopen_(os|io|package|debug)[^\n]*" "" init "${init}")
file(CONFIGURE OUTPUT linit.c CONTENT "${init}" @ONLY)
add_library(walk_lua OBJECT ${lua_sources} "${CMAKE_CURRENT_BINARY_DIR}/linit.c")
target_include_directories(walk_lua PRIVATE "${lua_dir}")

# graph.lua uses LuaJIT's bit.bor for access flags. Lua 5.4 has native bitwise OR.
file(READ "${VALHALLA_SOURCE_DIR}/lua/graph.lua" graph)
set(graph "local bit = {}
function bit.bor(...)
    local result = 0
    for _, value in ipairs({...}) do result = result | value end
    return result
end
${graph}")
file(CONFIGURE OUTPUT graph.lua CONTENT "${graph}" @ONLY)
set(lua_header "${CMAKE_CURRENT_BINARY_DIR}/graph_lua_proc.h")
add_custom_command(OUTPUT "${lua_header}"
    COMMAND "${CMAKE_COMMAND}" -P "${VALHALLA_SOURCE_DIR}/cmake/ValhallaBin2Header.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/graph.lua" "${lua_header}" --variable-name lua_graph_lua
    DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/graph.lua"
    VERBATIM)

set(stages complexrestrictionbuilder countryaccess dataquality directededgebuilder edgeinfobuilder
    ferry_connections graphbuilder graphenhancer graphfilter graphtilebuilder graphvalidator
    linkclassification luatagtransform node_expander osmaccessrestriction osmdata osmrestriction
    osmway pbfgraphparser restrictionbuilder timeparsing util way_edges_processor)
list(TRANSFORM stages PREPEND "${VALHALLA_SOURCE_DIR}/src/mjolnir/")
list(TRANSFORM stages APPEND ".cc")
target_sources(valhalla PRIVATE ${stages} "${lua_header}" $<TARGET_OBJECTS:walk_lua>)
target_include_directories(valhalla PRIVATE "${lua_dir}" ${libosmium_include_dirs})
# Match libosmium's Buffer layout in the app's PBF exporter, including Debug.
set_source_files_properties(${stages}
    PROPERTIES COMPILE_DEFINITIONS NDEBUG COMPILE_OPTIONS -O2)
