add_executable(acordion-cli-fast
    main.cpp
    midi_writer.cpp
    renderer.cpp
)
target_include_directories(acordion-cli-fast PRIVATE 
    /usr/include/x86_64-linux-gnu/qt6
    /usr/include/x86_64-linux-gnu/qt6/QtCore
    /usr/include/x86_64-linux-gnu/qt6/QtGui
    /usr/include/x86_64-linux-gnu/qt6/QtWidgets
    ${CMAKE_CURRENT_SOURCE_DIR} 
    ${CMAKE_CURRENT_SOURCE_DIR}/../..
    ${CMAKE_CURRENT_SOURCE_DIR}/../../src
)
target_compile_definitions(acordion-cli-fast PRIVATE ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../assets")
target_link_libraries(acordion-cli-fast PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets
    ${OpenCV_LIBS}
)
