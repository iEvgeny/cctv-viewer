find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Test)

add_executable(test-credential-redaction
    tst_credentialredactor.cpp
)
target_include_directories(test-credential-redaction PRIVATE ../src)
target_link_libraries(test-credential-redaction PRIVATE
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Test
)
add_test(NAME credential-redaction COMMAND test-credential-redaction)

add_executable(test-viewport-layout-model
    tst_viewportlayoutmodel.cpp
    ../src/viewportlayoutmodel.cpp
    ../src/viewportlayoutmodel.h
    ../src/viewportlayoutcollectionmodel.cpp
    ../src/viewportlayoutcollectionmodel.h
)
target_include_directories(test-viewport-layout-model PRIVATE ../src ../src/qmlav/src)
target_link_libraries(test-viewport-layout-model PRIVATE
    Qt${QT_VERSION_MAJOR}::Qml
    Qt${QT_VERSION_MAJOR}::Multimedia
    Qt${QT_VERSION_MAJOR}::Test
)
add_test(NAME viewport-layout-model COMMAND test-viewport-layout-model)

add_executable(test-viewport-layout
    tst_viewportlayout.cpp
    ../src/viewport.cpp
    ../src/viewport.h
    ../src/viewportlayout.cpp
    ../src/viewportlayout.h
    ../src/viewportlayoutmodel.cpp
    ../src/viewportlayoutmodel.h
)
target_include_directories(test-viewport-layout PRIVATE ../src ../src/qmlav/src)
target_link_libraries(test-viewport-layout PRIVATE
    Qt${QT_VERSION_MAJOR}::Quick
    Qt${QT_VERSION_MAJOR}::Multimedia
    Qt${QT_VERSION_MAJOR}::Test
)
add_test(NAME viewport-layout COMMAND test-viewport-layout)
set_tests_properties(viewport-layout PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_SCALE_FACTOR=1.5")
