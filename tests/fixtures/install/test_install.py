"""Unprivileged transaction tests. Run: python3 -B tests/fixtures/install/test_install.py -v"""

from pathlib import Path
import os
import subprocess
import tempfile
import unittest

SCRIPT = Path(__file__).resolve().parents[3] / "install.sh"


class InstallerTests(unittest.TestCase):
    def run_functions(self, body, *args):
        # Source the actual script, without invoking main or altering its source.
        # Only transaction/build functions receive temporary filesystem paths.
        result = subprocess.run(
            ["bash", "-c", 'source "$1"; shift; systemctl() { :; }; ' + body,
             "bash", str(SCRIPT), *map(str, args)],
            capture_output=True, text=True,
        )
        return result

    def test_help_and_bad_flags(self):
        for args, expected in [(["--help"], 0), (["--dll"], 1),
                               (["--dll", "--help"], 1),
                               (["--unknown"], 1), (["--uninstall", "--dll", "x"], 1)]:
            with self.subTest(args=args):
                result = subprocess.run(["bash", str(SCRIPT), *args],
                                        capture_output=True, text=True)
                self.assertEqual(result.returncode, expected, result.stderr)
                if args == ["--dll", "--help"]:
                    self.assertIn("--dll requires a file", result.stderr)
                else:
                    self.assertIn("Usage:", result.stdout + result.stderr)

    def test_nixos_preflight(self):
        # Read the OS through Bash too, so quoted ID forms have the same meaning.
        os_id = subprocess.check_output(
            ["bash", "-c", '. /etc/os-release; printf "%s" "$ID"'], text=True)
        if os_id != "nixos":
            self.skipTest("NixOS-only preflight")
        with tempfile.TemporaryDirectory() as directory:
            result = subprocess.run(
                ["bash", str(SCRIPT), "--dll", "/nonexistent/engine.dll"],
                cwd=directory, capture_output=True, text=True)
        self.assertEqual(result.returncode, 1)
        self.assertIn("NixOS detected", result.stderr)
        self.assertNotIn("not found", result.stderr)

    def test_install_and_uninstall_preserve_unrelated_files(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            stage = root / "stage"
            stage.mkdir()
            (stage / "GoodixEngineAdapter.dll").write_bytes(b"fixture")
            (root / "enrolled-print").write_text("keep")
            result = self.run_functions('install_files "$1" "$2" "$3"',
                                        stage, root / "prefix", root / "dropins")
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual((root / "prefix/GoodixEngineAdapter.dll").read_bytes(), b"fixture")
            config = (root / "dropins/90-goodix.conf").read_text()
            self.assertIn(f"Environment=LD_LIBRARY_PATH={root}/prefix/lib", config)
            self.assertIn(f"Environment=GOODIX_ENGINE_DLL_PATH={root}/prefix/GoodixEngineAdapter.dll", config)
            self.assertNotIn("ExecStart", config)
            (root / "dropins/user.conf").write_text("keep")
            result = self.run_functions('uninstall_files "$1" "$2"',
                                        root / "prefix", root / "dropins")
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertFalse((root / "prefix").exists())
            self.assertFalse((root / "dropins/90-goodix.conf").exists())
            self.assertEqual((root / "dropins/user.conf").read_text(), "keep")
            self.assertEqual((root / "enrolled-print").read_text(), "keep")

    def test_existing_destinations_and_symlinks_are_refused(self):
        for existing in ("prefix", "prefix-symlink", "dropin-dir-symlink", "dropin-dir-file"):
            with self.subTest(existing=existing), tempfile.TemporaryDirectory() as directory:
                root = Path(directory)
                (root / "stage").mkdir()
                if existing == "prefix-symlink":
                    (root / "prefix").symlink_to(root / "absent")
                elif existing == "dropin-dir-symlink":
                    (root / "elsewhere").mkdir()
                    (root / "dropins").symlink_to(root / "elsewhere", target_is_directory=True)
                elif existing == "dropin-dir-file":
                    (root / "dropins").write_text("keep")
                else:
                    (root / "prefix").mkdir()
                    (root / "prefix/user-file").write_text("keep")
                result = self.run_functions('install_files "$1" "$2" "$3"',
                                            root / "stage", root / "prefix", root / "dropins")
                self.assertNotEqual(result.returncode, 0)
                if existing == "prefix-symlink":
                    self.assertTrue((root / "prefix").is_symlink())
                elif existing == "dropin-dir-symlink":
                    self.assertTrue((root / "dropins").is_symlink())
                    self.assertEqual(list((root / "elsewhere").iterdir()), [])
                elif existing == "dropin-dir-file":
                    self.assertEqual((root / "dropins").read_text(), "keep")
                else:
                    self.assertEqual((root / "prefix/user-file").read_text(), "keep")

    def test_failed_copy_or_reload_rolls_back_only_new_paths(self):
        for failure in ('cp() { touch "${@: -1}/partial-copy"; return 1; };',
                        'systemctl() { return 1; };'):
            with self.subTest(failure=failure), tempfile.TemporaryDirectory() as directory:
                root = Path(directory)
                (root / "stage").mkdir()
                (root / "unrelated").write_text("keep")
                result = self.run_functions(failure + ' install_files "$1" "$2" "$3"',
                                            root / "stage", root / "prefix", root / "dropins")
                self.assertNotEqual(result.returncode, 0)
                self.assertFalse((root / "prefix").exists())
                self.assertFalse((root / "dropins").exists())
                self.assertEqual((root / "unrelated").read_text(), "keep")

    def test_existing_dropin_directory_survives_install_and_uninstall(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            stage, prefix, dropins = (root / name for name in ("stage", "prefix", "dropins"))
            stage.mkdir()
            dropins.mkdir()
            unrelated = dropins / "other.conf"
            unrelated.write_text("keep")
            result = self.run_functions('install_files "$1" "$2" "$3"',
                                        stage, prefix, dropins)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(unrelated.read_text(), "keep")
            unrelated.unlink()  # A pre-existing directory survives even if now empty.
            result = self.run_functions('uninstall_files "$1" "$2"', prefix, dropins)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertFalse(prefix.exists())
            self.assertEqual(list(dropins.iterdir()), [])

    def test_existing_dropin_and_symlink_are_never_overwritten(self):
        for symlink in (False, True):
            with self.subTest(symlink=symlink), tempfile.TemporaryDirectory() as directory:
                root = Path(directory)
                stage, prefix, dropins = (root / name for name in ("stage", "prefix", "dropins"))
                stage.mkdir()
                dropins.mkdir()
                existing = dropins / "90-goodix.conf"
                if symlink:
                    existing.symlink_to(root / "absent")
                else:
                    existing.write_text("keep")
                result = self.run_functions('install_files "$1" "$2" "$3"',
                                            stage, prefix, dropins)
                self.assertNotEqual(result.returncode, 0)
                self.assertFalse(prefix.exists())
                if symlink:
                    self.assertEqual(existing.readlink(), root / "absent")
                else:
                    self.assertEqual(existing.read_text(), "keep")

    def test_reload_failure_preserves_preexisting_dropin_directory(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            stage, prefix, dropins = (root / name for name in ("stage", "prefix", "dropins"))
            stage.mkdir()
            dropins.mkdir()
            unrelated = dropins / "other.conf"
            unrelated.write_text("keep")
            result = self.run_functions(
                'systemctl() { [ -f "$dropin" ] && { echo induced-reload-failure >&2; return 1; }; return 0; }; '
                'dropin="$3/90-goodix.conf"; install_files "$1" "$2" "$3"',
                stage, prefix, dropins,
            )
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("induced-reload-failure", result.stderr)
            self.assertFalse(prefix.exists())
            self.assertEqual(list(dropins.iterdir()), [unrelated])
            self.assertEqual(unrelated.read_text(), "keep")

    def test_install_losing_dropin_creation_race_preserves_other_file(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            stage, prefix, dropins = (root / name for name in ("stage", "prefix", "dropins"))
            stage.mkdir()
            dropins.mkdir()
            result = self.run_functions(
                'ln() { printf "%s\\n" "first writer" > "${@: -1}"; command ln "$@"; }; '
                'install_files "$1" "$2" "$3"',
                stage, prefix, dropins,
            )
            self.assertNotEqual(result.returncode, 0)
            self.assertFalse(prefix.exists())
            self.assertEqual(list(dropins.iterdir()), [dropins / "90-goodix.conf"])
            self.assertEqual((dropins / "90-goodix.conf").read_text(), "first writer\n")

    def test_interrupt_immediately_after_link_rolls_back_install(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            stage, prefix, dropins = (root / name for name in ("stage", "prefix", "dropins"))
            stage.mkdir()
            result = self.run_functions(
                'ln() { command ln "$@"; kill -TERM "$BASHPID"; }; '
                'install_files "$1" "$2" "$3"',
                stage, prefix, dropins,
            )
            self.assertEqual(result.returncode, 143, result.stderr)
            self.assertFalse(prefix.exists())
            self.assertFalse(dropins.exists())

    def test_interrupt_during_install_setup_removes_only_owned_paths(self):
        for interrupted in ("prefix", "dropins", "temp-dropin"):
            with self.subTest(interrupted=interrupted), tempfile.TemporaryDirectory() as directory:
                root = Path(directory)
                stage, prefix, dropins = (root / name for name in ("stage", "prefix", "dropins"))
                stage.mkdir()
                if interrupted == "temp-dropin":
                    dropins.mkdir()
                    (dropins / "other.conf").write_text("keep")
                result = self.run_functions(r'''
                    interrupt_install() {
                        local creator=$BASHPID installer_pid
                        if (( BASH_SUBSHELL == 1 )); then
                            installer_pid=$creator
                        else
                            read -r installer_pid <<< "$(ps -o ppid= -p "$creator")"
                        fi
                        kill -TERM "$installer_pid"
                    }
                    mkdir() {
                        command mkdir "$@" || return
                        if [[ ${!#} == */"$interrupt_at" ]]; then interrupt_install; fi
                    }
                    mktemp() {
                        command mktemp "$@" || return
                        if [[ $interrupt_at == temp-dropin ]]; then interrupt_install; fi
                    }
                    interrupt_at=$4
                    install_files "$1" "$2" "$3"
                ''', stage, prefix, dropins, interrupted)
                self.assertEqual(result.returncode, 143, result.stderr)
                expected = {stage, dropins} if interrupted == "temp-dropin" else {stage}
                self.assertEqual(set(root.iterdir()), expected)
                if interrupted == "temp-dropin":
                    self.assertEqual(list(dropins.iterdir()), [dropins / "other.conf"])
                    self.assertEqual((dropins / "other.conf").read_text(), "keep")
                result = self.run_functions('install_files "$1" "$2" "$3"', stage, prefix, dropins)
                self.assertEqual(result.returncode, 0, result.stderr)

    def test_uninstall_removes_empty_owned_directory_from_v1_install(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            prefix, dropins = (root / name for name in ("prefix", "dropins"))
            prefix.mkdir()
            dropins.mkdir()
            marker = "goodix-5e0a private install v1"
            (prefix / ".goodix-install").write_text(f"{marker}\n")
            (dropins / "90-goodix.conf").write_text(
                f"# {marker}\n[Service]\n"
                f"Environment=LD_LIBRARY_PATH={prefix}/lib\n"
                f"Environment=GOODIX_ENGINE_DLL_PATH={prefix}/GoodixEngineAdapter.dll\n"
            )
            result = self.run_functions('uninstall_files "$1" "$2"', prefix, dropins)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertFalse(prefix.exists())
            self.assertFalse(dropins.exists())

    def test_uninstall_refuses_changed_ownership_records(self):
        for changed in ("prefix/.goodix-install", "dropins/90-goodix.conf"):
            with self.subTest(changed=changed), tempfile.TemporaryDirectory() as directory:
                root = Path(directory)
                (root / "stage").mkdir()
                result = self.run_functions('install_files "$1" "$2" "$3"',
                                            root / "stage", root / "prefix", root / "dropins")
                self.assertEqual(result.returncode, 0, result.stderr)
                (root / changed).write_text("user change")
                result = self.run_functions('uninstall_files "$1" "$2"',
                                            root / "prefix", root / "dropins")
                self.assertNotEqual(result.returncode, 0)
                self.assertTrue((root / "prefix").is_dir())
                self.assertTrue((root / "dropins/90-goodix.conf").is_file())

    def test_build_stages_without_privilege_and_fetch_falls_back(self):
        self.assertNotEqual(os.geteuid(), 0, "Run installer fixtures unprivileged")
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "input.dll").write_bytes(b"fixture")
            # Stand-ins create only under $1, never under the requested prefix.
            result = self.run_functions(r'''
                git() {
                    if [[ $1 == -C && $3 == fetch ]]; then return 1; fi
                    if [[ $1 == apply ]]; then return 0; fi # core patch: guarded by tier5 content test
                    if [[ $1 == clone ]]; then
                        mkdir -p "$3/libfprint/drivers/goodixtls"
                        echo 1.94.5 > "$3/meson.build"
                        echo FP_DEVICE_RETRY_REMOVE_FINGER, > "$3/libfprint/fp-device.h"
                        touch "$3/fallback-used"
                    fi
                }
                meson() { printf '%s\n' "$@" > meson-args; }
                ninja() {
                    if [[ ${3:-} == install ]]; then
                        [[ -n ${DESTDIR:-} ]] || return 1
                        mkdir -p "$DESTDIR/opt/goodix-libfprint/lib"
                        echo fixture > "$DESTDIR/opt/goodix-libfprint/lib/libfprint-2.so.2"
                    fi
                }
                sudo() { echo 'Unexpected privilege escalation' >&2; return 1; }
                build_stage "$1" "$2" "$1/input.dll"
            ''', root, SCRIPT.parent)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertTrue((root / "libfprint/fallback-used").exists())
            # build_stage owns the copy; the core patch's content is guarded
            # by the tier5 content test (mock git cannot represent it here).
            copied = root / "libfprint/libfprint/drivers/goodixtls/goodix5e0a.c"
            self.assertTrue(copied.exists(), "driver sources must be copied into the tree")
            self.assertEqual(copied.read_text(),
                             (SCRIPT.parent / "libfprint-driver/goodix5e0a.c").read_text())
            args = (root / "libfprint/meson-args").read_text()
            self.assertIn("--prefix=/opt/goodix-libfprint", args)
            self.assertIn("-Dudev_rules=disabled", args)
            self.assertEqual((root / "stage/opt/goodix-libfprint/GoodixEngineAdapter.dll").read_bytes(), b"fixture")

    def test_build_only_failed_output_copy_allows_retry(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            dll = root / "input.dll"
            dll.write_bytes(b"fixture")
            output = root / "output tree"
            mocked_build = r'''
                cd "$1"
                uname() { printf 'x86_64\n'; }
                git() { :; }
                pkg-config() { :; }
                meson() { :; }
                ninja() { :; }
                gcc() { :; }
                g++() { :; }
                sudo() { echo 'Unexpected privilege escalation' >&2; return 1; }
                build_stage() {
                    mkdir -p "$1/stage/opt/goodix-libfprint"
                    command cp "$3" "$1/stage/opt/goodix-libfprint/GoodixEngineAdapter.dll"
                }
                cp() {
                    if [[ "$1" == -R && "$FAIL_OUTPUT_COPY" == true ]]; then
                        touch "${@: -1}/partial-copy"
                        echo "induced-copy-failure" >&2
                        return 1
                    fi
                    command cp "$@"
                }
                main --dll ./input.dll --build-only './output tree/'
            '''
            result = self.run_functions("FAIL_OUTPUT_COPY=true; " + mocked_build, root)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("induced-copy-failure", result.stderr)
            self.assertEqual(list(root.iterdir()), [dll])
            result = self.run_functions("FAIL_OUTPUT_COPY=false; " + mocked_build, root)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(
                (output / "opt/goodix-libfprint/GoodixEngineAdapter.dll").read_bytes(),
                b"fixture",
            )
            self.assertEqual(set(root.iterdir()), {dll, output})

    def test_publish_keeps_destination_created_during_build(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            stage = root / "stage"
            stage.mkdir()
            (stage / "candidate").write_text("staged output")
            output = root / "output"
            result = self.run_functions(
                'mv() { mkdir -- "${@: -1}"; printf "keep" > "${@: -1}/other"; command mv "$@"; }; '
                'publish_build_output "$1" "$2"',
                stage, output,
            )
            self.assertNotEqual(result.returncode, 0)
            self.assertEqual((output / "other").read_text(), "keep")
            self.assertEqual(list(output.iterdir()), [output / "other"])
            self.assertEqual(set(root.iterdir()), {stage, output})

    def test_interrupt_during_build_setup_removes_staging_directory(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            stage = root / "stage"
            stage.mkdir()
            output = root / "output"
            result = self.run_functions(r'''
                mktemp() {
                    local creator=$BASHPID publisher_pid
                    command mktemp "$@" || return
                    read -r publisher_pid <<< "$(ps -o ppid= -p "$creator")"
                    kill -TERM "$publisher_pid"
                }
                publish_build_output "$1" "$2"
            ''', stage, output)
            self.assertEqual(result.returncode, 143, result.stderr)
            self.assertEqual(list(root.iterdir()), [stage])
            result = self.run_functions('publish_build_output "$1" "$2"', stage, output)
            self.assertEqual(result.returncode, 0, result.stderr)

    def test_publish_preserves_newlines_in_output_path(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            stage = root / "stage"
            stage.mkdir()
            (stage / "candidate").write_text("staged output")
            parent = root / "parent\n"
            parent.mkdir()
            output = parent / "output\n"
            result = self.run_functions('publish_build_output "$1" "$2"', stage, str(output) + "//")
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(list(parent.iterdir()), [output])
            self.assertEqual((output / "candidate").read_text(), "staged output")


if __name__ == "__main__":
    unittest.main()
