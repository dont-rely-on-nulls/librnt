{ pkgs, librnt }:

let
  programs = pkgs.runCommandCC "librnt-integration-programs" {
    src = ./.;
    buildInputs = [ librnt ];
    strictDeps = true;
  } ''
    mkdir -p "$out/bin"
    for test in channel sessions; do
      cc -std=c17 -Wall -Wextra -Wpedantic "$src/$test.c" -lrnt \
        -o "$out/bin/librnt-$test"
    done
  '';
in
pkgs.testers.runNixOSTest {
  name = "librnt-integration";
  requiredFeatures.kvm = false;
  qemu.forceAccel = false;

  nodes.machine.systemd.services.librnt-integration.serviceConfig = {
    Type = "oneshot";
    DynamicUser = true;
    ExecStart = [
      "${programs}/bin/librnt-channel"
      "${programs}/bin/librnt-sessions"
    ];
    TimeoutStartSec = 60;
    LimitCORE = 0; # The session tests intentionally crash a subprocess.
  };

  testScript = ''
    machine.wait_for_unit("multi-user.target")
    status, _ = machine.execute("systemctl start librnt-integration.service")
    journal = machine.succeed("journalctl -b -u librnt-integration.service --no-pager")
    print(journal)
    assert status == 0, "librnt integration service failed"
  '';
}
