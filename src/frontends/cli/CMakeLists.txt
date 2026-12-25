# loom: the Qt-free command-line client of loomd (target loom-cli, binary loom; the DMS frontend's
# binary will be renamed to loom-dms).
add_executable(loom-cli
    main.cpp
    App.h App.cpp
    Help.h Help.cpp
    Commands.cpp Arc.h Arc.cpp ExtArc.cpp
    Flow.h Flow.cpp Ext.h Ext.cpp ExtDevice.cpp ExtEdit.cpp ExtEdit2.cpp ExtView.cpp ExtMuse.cpp ExtItem.cpp ExtPage.cpp ExtNow.cpp ExtRadio.cpp ExtShelf.cpp ExtMisc.cpp ExtAccount.cpp Verbs.h Verbs.cpp VerbTable.inc VerbTable2.inc VerbTable3.inc VerbTable4.inc VerbTable5.inc
)
set_target_properties(loom-cli PROPERTIES OUTPUT_NAME loom AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
target_compile_definitions(loom-cli PRIVATE LOOM_VERSION="${PROJECT_VERSION}")
target_link_libraries(loom-cli PRIVATE loom_client2)
target_compile_options(loom-cli PRIVATE -Wall -Wextra)
target_precompile_headers(loom-cli PRIVATE
    <nlohmann/json.hpp>
    <string>
    <vector>
    <functional>
    <base/Json.h>
)

include(GNUInstallDirs)
install(TARGETS loom-cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES loom.1 DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)
install(FILES completions/loom.fish DESTINATION ${CMAKE_INSTALL_DATADIR}/fish/vendor_completions.d)
install(FILES completions/loom.bash DESTINATION ${CMAKE_INSTALL_DATADIR}/bash-completion/completions RENAME loom)
install(FILES completions/_loom DESTINATION ${CMAKE_INSTALL_DATADIR}/zsh/site-functions)
