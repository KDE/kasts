# SPDX-FileCopyrightText: 2020 Tobias Fella <tobias.fella@kde.org>
# SPDX-FileCopyrightText: 2023 Bart De Vries <bart@mogwai.be>
# SPDX-License-Identifier: BSD-2-Clause

add_subdirectory(kmediasession)

add_executable(kasts
    main.cpp
    audiomanager.cpp
    database.cpp
    datamanager.cpp
    datatypes.cpp
    feed.cpp
    fetcher.cpp
    statistics.cpp
    utils/enclosuredownloadjob.cpp
    utils/storagemanager.cpp
    utils/storagemovejob.cpp
    utils/updatefeedjob.cpp
    utils/fetchfeedsjob.cpp
    utils/systrayicon.cpp
    utils/networkaccessmanager.cpp
    utils/networkaccessmanagerfactory.cpp
    utils/networkconnectionmanager.cpp
    utils/colorschemer.cpp
    utils/entryutils.cpp
    utils/utils.cpp
    models/abstractepisodemodel.cpp
    models/abstractepisodeproxymodel.cpp
    models/chaptermodel.cpp
    models/feedsmodel.cpp
    models/feedsproxymodel.cpp
    models/entriesmodel.cpp
    models/entriesproxymodel.cpp
    models/queuemodel.cpp
    models/episodemodel.cpp
    models/episodeproxymodel.cpp
    models/episodeselectionmodel.cpp
    models/errorlogmodel.cpp
    models/abstractpodcastsearchmodel.cpp
    models/podcastindexsearchmodel.cpp
    models/itunessearchmodel.cpp
    models/unsubscribedentriesmodel.cpp
    models/unsubscribedentriesproxymodel.cpp
    sync/sync.cpp
    sync/syncjob.cpp
    sync/syncutils.cpp
    sync/gpodder/gpodder.cpp
    sync/gpodder/genericrequest.cpp
    sync/gpodder/loginrequest.cpp
    sync/gpodder/logoutrequest.cpp
    sync/gpodder/devicerequest.cpp
    sync/gpodder/syncrequest.cpp
    sync/gpodder/updatesyncrequest.cpp
    sync/gpodder/updatedevicerequest.cpp
    sync/gpodder/subscriptionrequest.cpp
    sync/gpodder/uploadsubscriptionrequest.cpp
    sync/gpodder/episodeactionrequest.cpp
    sync/gpodder/uploadepisodeactionrequest.cpp
)

# define custom resource paths
set_source_files_properties(../kasts.svg PROPERTIES
    QT_RESOURCE_ALIAS icons/kasts.svg
)
set_source_files_properties(../icons/media-playback-cloud.svg PROPERTIES
    QT_RESOURCE_ALIAS icons/media-playback-cloud.svg
)
set_source_files_properties(../icons/kasts-tray-light.svg PROPERTIES
    QT_RESOURCE_ALIAS icons/kasts-tray-light.svg
)
set_source_files_properties(../icons/kasts-tray-dark.svg PROPERTIES
    QT_RESOURCE_ALIAS icons/kasts-tray-dark.svg
)

# add icons needed by c++
qt_add_resources(kasts "icons"
    FILES
        ../kasts.svg
        ../icons/media-playback-cloud.svg
        ../icons/kasts-tray-light.svg
        ../icons/kasts-tray-dark.svg
)

qt_add_qml_module(kasts URI org.kde.kasts
    QML_FILES
        qml/Main.qml
        qml/FeedListPage.qml
        qml/FeedListGridView.qml
        qml/EntryPage.qml
        qml/FeedDetailsPage.qml
        qml/AddFeedPage.qml
        qml/AddFeedSheet.qml
        qml/FeedListDelegate.qml
        qml/Mobile/MinimizedPlayerControls.qml
        qml/Mobile/MobilePlayerControls.qml
        qml/VolumeSlider.qml
        qml/Mobile/FooterBar.qml
        qml/Mobile/BottomToolbar.qml
        qml/QueuePage.qml
        qml/EpisodeListPage.qml
        qml/ErrorList.qml
        qml/ErrorListOverlay.qml
        qml/GenericHeader.qml
        qml/GenericEntryDelegate.qml
        qml/GenericEntryListView.qml
        qml/DiscoverPage.qml
        qml/ImageWithFallback.qml
        qml/UpdateNotification.qml
        qml/KastsGlobalDrawer.qml
        qml/Desktop/HeaderBar.qml
        qml/Desktop/DesktopPlayerControls.qml
        qml/PlaybackRateMenu.qml
        qml/PlaybackRateCustomizerDialog.qml
        qml/ErrorNotification.qml
        qml/ConnectionCheckAction.qml
        qml/ChapterListDelegate.qml
        qml/ChapterDialog.qml
        qml/SyncPasswordOverlay.qml
        qml/DatabaseErrorDialog.qml
        qml/RemoveArchiveRestoreFeedsDialog.qml
        qml/Settings/SettingsView.qml
        qml/Settings/AppearanceSettingsPage.qml
        qml/Settings/PlaybackSettingsPage.qml
        qml/Settings/DownloadSettingsPage.qml
        qml/Settings/StorageDirDialog.qml
        qml/Settings/NetworkSettingsPage.qml
        qml/Settings/StorageSettingsPage.qml
        qml/Settings/SynchronizationSettingsPage.qml
        qml/Settings/ErrorListPage.qml
        qml/SleepTimerDialog.qml
        qml/FullScreenImage.qml
        qml/GlobalSearchField.qml
        qml/SearchBar.qml
        qml/FilterInlineMessage.qml
        qml/ChapterSlider.qml
    RESOURCES
        ../icons/media-playback-cloud.svg
        ../kasts.svg
    DEPENDENCIES
        org.kde.kmediasession
        QtCore
        QtQuick
    IMPORTS
        org.kde.config
)

set(kasts_INCLUDEDIRS
        ${CMAKE_BINARY_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/models
        ${CMAKE_CURRENT_SOURCE_DIR}/utils
        ${CMAKE_CURRENT_SOURCE_DIR}/sync
)

ecm_qt_declare_logging_category(kasts
    HEADER "audiologging.h"
    IDENTIFIER "kastsAudio"
    CATEGORY_NAME "org.kde.kasts.audio"
    DEFAULT_SEVERITY Info
)

ecm_qt_declare_logging_category(kasts
    HEADER "databaselogging.h"
    IDENTIFIER "kastsDatabase"
    CATEGORY_NAME "org.kde.kasts.database"
    DEFAULT_SEVERITY Info
)

ecm_qt_declare_logging_category(kasts
    HEADER "datamanagerlogging.h"
    IDENTIFIER "kastsDataManager"
    CATEGORY_NAME "org.kde.kasts.datamanager"
    DEFAULT_SEVERITY Info
)

ecm_qt_declare_logging_category(kasts
    HEADER "enclosuredownloadlogging.h"
    IDENTIFIER "kastsEnclosureDownload"
    CATEGORY_NAME "org.kde.kasts.enclosuredownload"
    DEFAULT_SEVERITY Info
)

ecm_qt_declare_logging_category(kasts
    HEADER "models/entriesmodellogging.h"
    IDENTIFIER "kastsEntriesModel"
    CATEGORY_NAME "org.kde.kasts.entriesmodel"
    DEFAULT_SEVERITY Info
)

ecm_qt_declare_logging_category(kasts
    HEADER "models/entriesproxymodellogging.h"
    IDENTIFIER "kastsEntriesProxyModel"
    CATEGORY_NAME "org.kde.kasts.entriesproxymodel"
    DEFAULT_SEVERITY Info
)

ecm_qt_declare_logging_category(kasts
    HEADER "fetcherlogging.h"
    IDENTIFIER "kastsFetcher"
    CATEGORY_NAME "org.kde.kasts.fetcher"
    DEFAULT_SEVERITY Info
)

ecm_qt_declare_logging_category(kasts
    HEADER "models/downloadmodellogging.h"
    IDENTIFIER "kastsDownloadModel"
    CATEGORY_NAME "org.kde.kasts.downloadmodel"
    DEFAULT_SEVERITY Info
)

ecm_qt_declare_logging_category(kasts
    HEADER "models/episodemodellogging.h"
    IDENTIFIER "kastsEpisodeModel"
    CATEGORY_NAME "org.kde.kasts.episodemodel"
    DEFAULT_SEVERITY Info
)

ecm_qt_declare_logging_category(kasts
    HEADER "models/queuemodellogging.h"
    IDENTIFIER "kastsQueueModel"
    CATEGORY_NAME "org.kde.kasts.queuemodel"
    DEFAULT_SEVERITY Info
)

ecm_qt_declare_logging_category(kasts
    HEADER "networkconnectionmanagerlogging.h"
    IDENTIFIER "kastsNetworkConnectionManager"
    CATEGORY_NAME "org.kde.kasts.networkconnectionmanager"
    DEFAULT_SEVERITY Info
)

ecm_qt_declare_logging_category(kasts
    HEADER "objectslogging.h"
    IDENTIFIER "kastsObjects"
    CATEGORY_NAME "org.kde.kasts.objects"
    DEFAULT_SEVERITY Info
)

ecm_qt_declare_logging_category(kasts
    HEADER "statisticslogging.h"
    IDENTIFIER "kastsStatistics"
    CATEGORY_NAME "org.kde.kasts.statistics"
    DEFAULT_SEVERITY Info
)

ecm_qt_declare_logging_category(kasts
    HEADER "storagemanagerlogging.h"
    IDENTIFIER "kastsStorageManager"
    CATEGORY_NAME "org.kde.kasts.storagemanager"
    DEFAULT_SEVERITY Info
)

ecm_qt_declare_logging_category(kasts
    HEADER "storagemovejoblogging.h"
    IDENTIFIER "kastsStorageMoveJob"
    CATEGORY_NAME "org.kde.kasts.storagemovejob"
    DEFAULT_SEVERITY Info
)

ecm_qt_declare_logging_category(kasts
    HEADER "synclogging.h"
    IDENTIFIER "kastsSync"
    CATEGORY_NAME "org.kde.kasts.sync"
    DEFAULT_SEVERITY Info
)

ecm_qt_declare_logging_category(kasts
    HEADER "updaterlogging.h"
    IDENTIFIER "kastsUpdater"
    CATEGORY_NAME "org.kde.kasts.updater"
    DEFAULT_SEVERITY Info
)

ecm_qt_declare_logging_category(kasts
    HEADER "utils/entryutilslogging.h"
    IDENTIFIER "kastsEntryUtils"
    CATEGORY_NAME "org.kde.kasts.entryutils"
    DEFAULT_SEVERITY Info
)

if(ANDROID)
    target_sources(kasts
        PRIVATE
            android/android-adb-logger.h
            android/androidplayer.cpp
            android/androidplayerjni.cpp
    )

    ecm_qt_declare_logging_category(kasts
        HEADER "android/androidlogging.h"
        IDENTIFIER "kastsAndroid"
        CATEGORY_NAME "org.kde.kasts.android"
        DEFAULT_SEVERITY Info
        )

    set(kasts_INCLUDEDIRS
        ${kasts_INCLUDEDIRS}
        ${CMAKE_CURRENT_SOURCE_DIR}/android
    )
endif()

ecm_add_app_icon(kasts ICONS ${kasts_ICONS_PNG}
    ../icons/16-apps-kasts.png
    ../icons/24-apps-kasts.png
    ../icons/32-apps-kasts.png
    ../icons/48-apps-kasts.png
    ../icons/64-apps-kasts.png
    ../icons/128-apps-kasts.png
)

kconfig_target_kcfg_file(kasts
    FILE settingsmanager.kcfg
    CLASS_NAME SettingsManager
    MUTATORS
    GENERATE_PROPERTIES
    DEFAULT_VALUE_GETTERS
    PARENT_IN_CONSTRUCTOR
    SINGLETON
    GENERATE_MOC
    QML_REGISTRATION
)

kconfig_target_kcfg_file(kasts
    FILE kastsstate.kcfg
    CLASS_NAME KastsState
    MUTATORS
    GENERATE_PROPERTIES
    DEFAULT_VALUE_GETTERS
    SINGLETON
    GENERATE_MOC
    QML_REGISTRATION
)

target_include_directories(kasts
    PRIVATE
        ${kasts_INCLUDEDIRS}
)

target_link_libraries(kasts
    PRIVATE
        Qt::Core
        Qt::Qml
        Qt::Quick
        Qt::QuickControls2
        Qt::Sql
        Qt::Svg
        Qt::Xml
        Qt::Network
        KF6::Kirigami
        KF6::Syndication
        KF6::CoreAddons
        KF6::ConfigGui
        KF6::I18n
        KF6::I18nQml
        Taglib::Taglib
        ${QTKEYCHAIN_LIBRARIES}
        KF6::ThreadWeaver
        KF6::ColorScheme
        KF6::IconThemes
        KMediaSession
        KirigamiApp
)

if(TARGET KF6::BreezeIcons)
    target_link_libraries(kasts PRIVATE KF6::BreezeIcons)
    target_compile_definitions(kasts PRIVATE WITH_BREEZEICONS_LIB)
endif()

if(TARGET KF6::DBusAddons AND NOT WIN32)
    target_link_libraries(kasts PRIVATE KF6::DBusAddons)
    target_compile_definitions(kasts PRIVATE HAVE_KDBUSADDONS)
endif()

if(TARGET KF6::WindowSystem AND NOT WIN32)
    target_link_libraries(kasts PRIVATE KF6::WindowSystem)
    target_compile_definitions(kasts PRIVATE HAVE_WINDOWSYSTEM)
endif()

if(ANDROID)
    target_link_libraries(kasts
        PRIVATE
            Qt::CorePrivate
            OpenSSL::SSL
            log
    )
    if(SQLite3_FOUND)
        target_link_libraries(kasts PRIVATE SQLite::SQLite3)
    endif()

    if(ZLIB_FOUND)
        target_link_libraries(kasts PRIVATE ZLIB::ZLIB)
    endif()

    kirigami_package_breeze_icons(ICONS
        ${KIRIGAMI_ADDONS_ICONS}
        window-close
        window-close-symbolic
        delete
        settings-configure
        documentinfo
        tools-report-bug
        list-add
        list-remove
        view-refresh
        view-filter
        kasts
        mail-sent
        globe
        data-error
        rss
        bookmarks
        document-import
        document-export
        document-open-folder
        document-save
        process-stop
        edit-delete-remove
        edit-clear-all
        edit-select
        edit-select-all
        edit-select-none
        edit-copy
        edit-undo-symbolic
        database-symbolic
        download
        media-playlist-append
        media-seek-backward
        media-seek-forward
        media-skip-forward
        media-playback-start
        media-playback-pause
        view-media-playlist
        source-playlist
        arrow-down
        arrow-up
        go-next
        overflow-menu
        checkbox
        error
        search
        kt-add-feeds
        state-sync
        network-connect
        drive-harddisk
        preferences-desktop-theme-global
        dialog-ok
        dialog-cancel
        dialog-close
        dialog-warning
        computer
        computer-laptop
        network-server-database
        smartphone
        emblem-music-symbolic
        gpodder
        kaccounts-nextcloud
        clock
        viewimage
        audio-volume-muted
        audio-volume-high
        audio-volume-medium
        audio-volume-lowCO
        application-exit
        starred-symbolic
        non-starred-symbolic
        media-playback-cloud
        zoom-in
        zoom-out
        object-rotate-left
        object-rotate-right
        add-subtitle
        view-sort
        view-sort-descending
        view-sort-ascending
        view-sort-descending-name
        view-sort-ascending-name
        kde-symbolic
        emblem-unmounted
        emblem-added
        emblem-remove
        archive-insert
        archive-extract
    )
    ecm_add_android_apk(kasts ANDROID_DIR ${CMAKE_SOURCE_DIR}/android)
else()
    target_link_libraries(kasts PRIVATE Qt::Widgets KF6::Crash)
endif()

install(TARGETS kasts ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})

install(
    FILES settingsmanager.kcfg
    DESTINATION ${KDE_INSTALL_KCFGDIR}
    RENAME kasts.kcfg
)
