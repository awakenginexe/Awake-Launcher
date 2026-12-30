// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2022 Sefa Eyeoglu <contact@scrumplex.net>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * This file incorporates work covered by the following copyright and
 * permission notice:
 *
 *      Copyright 2013-2021 MultiMC Contributors
 *
 *      Licensed under the Apache License, Version 2.0 (the "License");
 *      you may not use this file except in compliance with the License.
 *      You may obtain a copy of the License at
 *
 *          http://www.apache.org/licenses/LICENSE-2.0
 *
 *      Unless required by applicable law or agreed to in writing, software
 *      distributed under the License is distributed on an "AS IS" BASIS,
 *      WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *      See the License for the specific language governing permissions and
 *      limitations under the License.
 */

#include <iostream>

#include "Application.h"
#include "BuildConfig.h"
#include "awake/StartupTelemetry.h"
#include "StartupTelemetryConfig.h"
#include <QTimer>
#ifdef AWAKE_WEB_ENABLED
#include "awake/web/AwakeWebEngine.h"
#endif

#if defined Q_OS_WIN32
#include "console/WindowsConsole.h"
#include "awake/integration/GameProcessGroup.h"
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000000;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 0;
}
#endif

int main(int argc, char* argv[])
{
#if defined Q_OS_WIN32
    const auto keeper = Awake::Integration::GameProcessGroup::runKeeper(argc, argv);
    if (keeper >= 0) return keeper;
#endif
#ifdef AWAKE_WEB_ENABLED
    Awake::Web::initialize();
    Q_INIT_RESOURCE(awake_web);
#endif
#if defined Q_OS_WIN32
    // used on Windows to attach the standard IO streams
    console::WindowsConsoleGuard _consoleGuard;
#endif

    // One native child (the web view host) must not turn every widget beside it into a native window: that costs 250 ms at startup.
    QCoreApplication::setAttribute(Qt::AA_DontCreateNativeWidgetSiblings);

    // initialize Qt
    Application app(argc, argv);
    switch (app.status()) {
        case Application::StartingUp:
        case Application::Initialized: {
            QTimer::singleShot(0, &app, [&app] {
                auto* telemetry = new Awake::StartupTelemetry(app.network(), Awake::PostHogProjectToken,
                    QUrl(Awake::PostHogHost), BuildConfig.versionString(), &app);
                telemetry->start();
            });
            Q_INIT_RESOURCE(multimc);
            Q_INIT_RESOURCE(backgrounds);
            Q_INIT_RESOURCE(documents);
            Q_INIT_RESOURCE(awakelauncher);
            Q_INIT_RESOURCE(awake_translations);

            Q_INIT_RESOURCE(pe_light);

            Q_INIT_RESOURCE(shaders);
            return app.exec();
        }
        case Application::Failed:
            return 1;
        case Application::Succeeded:
            return 0;
        default:
            return -1;
    }
}
