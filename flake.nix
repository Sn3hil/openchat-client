{
  description = "OpenChat Qt6 overlay client (Linux/Hyprland)";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
    flake-utils.url = "github:numtide/flake-utils";
  };

  outputs = { self, nixpkgs, flake-utils }:
    flake-utils.lib.eachSystem [ "x86_64-linux" "aarch64-linux" ] (system:
      let
        pkgs = nixpkgs.legacyPackages.${system};

        openchat-client = pkgs.stdenv.mkDerivation {
          pname = "openchat-client";
          version = "0.1.0";
          src = ./.;

          nativeBuildInputs = [
            pkgs.cmake
            pkgs.ninja
            pkgs.pkg-config
            pkgs.kdePackages.extra-cmake-modules
            pkgs.qt6.wrapQtAppsHook
          ];

          buildInputs = [
            pkgs.qt6.qtbase
            pkgs.qt6.qtwebsockets
            pkgs.qt6.qtwayland
            pkgs.qt6.qtsvg
            pkgs.kdePackages.layer-shell-qt
          ];

          cmakeFlags = [ "-DBUILD_TESTING=ON" ];

          qtWrapperArgs = [
            "--unset" "QT_QPA_PLATFORMTHEME"
            "--unset" "QT_STYLE_OVERRIDE"
          ];

          doCheck = true;
          checkPhase = ''
            runHook preCheck
            QT_QPA_PLATFORM=offscreen ctest --output-on-failure
            runHook postCheck
          '';

          meta = {
            description = "Translucent always-on-top chat overlay client for openchat";
            mainProgram = "openchat";
            platforms = pkgs.lib.platforms.linux;
          };
        };
      in {
        packages = {
          default = openchat-client;
          openchat-client = openchat-client;
        };

        apps.default = flake-utils.lib.mkApp {
          drv = openchat-client;
          name = "openchat";
        };

        devShells.default = pkgs.mkShell {
          inputsFrom = [ openchat-client ];
          packages = with pkgs; [ clang-tools gdb ];
          shellHook = ''
            export QT_PLUGIN_PATH="${pkgs.qt6.qtwayland}/lib/qt-6/plugins:${pkgs.qt6.qtbase}/lib/qt-6/plugins:${pkgs.qt6.qtsvg}/lib/qt-6/plugins:${pkgs.kdePackages.layer-shell-qt}/lib/qt-6/plugins''${QT_PLUGIN_PATH:+:$QT_PLUGIN_PATH}"
          '';
        };
      });
}
