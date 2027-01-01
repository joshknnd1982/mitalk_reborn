# MITalk for Speech Dispatcher, on NixOS and Sona Linux.
#
#   nix-build -E 'with import <nixpkgs> { config.allowUnfree = true; }; callPackage ./package.nix { }'
#
# What it installs:
#   bin/sd_mitalk               the Speech Dispatcher module (linux/)
#   bin/mitalk-say       says a text without Speech Dispatcher
#   bin/mitalk-voice-setup   adds the voice to your own Speech Dispatcher
#   bin/mitalk-settings  the engine's own settings
# nixos-module.nix adds the voice for everybody on a computer.
#
# License: the project this repository comes from, github.com/rommix0/mitalk_reborn,
# has not given its code a license yet, so the package says "unfree".
# The files in linux/ are under the MIT license.
{ lib, stdenv, python3, coreutils, pipewire }:

stdenv.mkDerivation {
  pname = "mitalk-speechd";
  version = "1.0.1";
  src = lib.cleanSource ./.;

  nativeBuildInputs = [ (python3.withPackages (p: [ p.numpy p.scipy ])) ];
  dontConfigure = true;

  buildPhase = ''
    runHook preBuild
    make -j$NIX_BUILD_CORES CC=$CC -C c
    $CC -std=gnu11 -O2 -Wall -Wextra -Ilinux -Ic \
      -DSDM_DATADIR="\"$out/share/mitalk\"" -o sd_mitalk \
      linux/sd_engine.c linux/adapter.c $(ls c/*.o | grep -v -e /main.o -e /audio.o) -lpthread -lm
    runHook postBuild
  '';

  doCheck = true;
  checkPhase = ''
    runHook preCheck
    make -j$NIX_BUILD_CORES CC=$CC -C c test
    export SDM_DATADIR="$PWD/data"
    python3 linux/test_module.py ./sd_mitalk
    runHook postCheck
  '';

  installPhase = ''
    runHook preInstall
    install -Dm755 sd_mitalk $out/bin/sd_mitalk
    mkdir -p $out/libexec/speech-dispatcher-modules $out/share/mitalk
    ln -s $out/bin/sd_mitalk $out/libexec/speech-dispatcher-modules/sd_mitalk
    install -Dm644 linux/mitalk.conf $out/etc/speech-dispatcher/modules/mitalk.conf
    cp data/lexicon.tsv data/cmudict.LICENSE $out/share/mitalk/
    for f in say settings voice-setup; do
      substitute linux/$f.sh $out/bin/mitalk-$f \
        --subst-var-by shell ${stdenv.shell} --subst-var out \
        --subst-var-by coreutils ${coreutils} \
        --subst-var-by module mitalk --subst-var-by command mitalk \
        --subst-var-by title "MITalk"
      chmod 755 $out/bin/mitalk-$f
    done
    mkdir -p $out/share/applications
    substitute linux/voice-setup.desktop $out/share/applications/mitalk-voice-setup.desktop \
      --subst-var-by command mitalk --subst-var-by title "MITalk"
    runHook postInstall
  '';

  passthru.speechdModules = [ "mitalk" ];

  meta = {
    description = "MITalk, the MIT text-to-speech system of 1979, an American English voice, for Speech Dispatcher";
    homepage = "https://github.com/joshknnd1982/mitalk_reborn";
    license = lib.licenses.unfree;
    platforms = [ "x86_64-linux" ];
    mainProgram = "mitalk-say";
  };
}
