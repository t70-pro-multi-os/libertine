# SPDX-License-Identifier: GPL-3.0-or-later

import ast
import json
import os
import signal
import stat
import subprocess
import sys
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock

import pytest

from libertine.ContainersConfig import ContainersConfig, read_container_config_file


@pytest.fixture
def registry(tmp_path, monkeypatch):
    monkeypatch.delenv('SNAP', raising=False)
    monkeypatch.delenv('SNAP_USER_COMMON', raising=False)
    monkeypatch.setenv('XDG_DATA_HOME', str(tmp_path / 'data'))
    return tmp_path / 'data' / 'libertine' / 'ContainersConfig.json'


def write_legacy_registry(registry):
    metadata = {
        'defaultContainer': 'legacy',
        'extraKey': {'opaque': ['retain']},
        'containerList': [{'id': 'legacy', 'customKey': 17}],
    }
    registry.parent.mkdir(parents=True)
    registry.write_text(json.dumps(metadata), encoding='utf-8')
    registry.chmod(0o640)
    return metadata


def test_reading_absent_registry_creates_nothing(registry):
    assert ContainersConfig().get_containers() == []
    assert read_container_config_file() == {}
    assert not registry.parent.parent.exists()


def test_interrupted_commit_does_not_truncate_registry(registry):
    metadata = write_legacy_registry(registry)
    original = registry.read_bytes()
    child = subprocess.run([sys.executable, '-c', '''
import os
import signal
from libertine.ContainersConfig import ContainersConfig

config = ContainersConfig()
os.replace = lambda *_: os.kill(os.getpid(), signal.SIGKILL)
config.update_container_locale('legacy', 'ko_KR.UTF-8')
'''])
    assert child.returncode == -signal.SIGKILL
    assert registry.read_bytes() == original
    assert read_container_config_file() == metadata

    ContainersConfig().update_container_locale('legacy', 'ko_KR.UTF-8')
    updated = read_container_config_file()
    assert updated['containerList'][0] == {
        'id': 'legacy', 'customKey': 17, 'locale': 'ko_KR.UTF-8',
    }
    assert updated['extraKey'] == metadata['extraKey']
    assert updated['defaultContainer'] == 'legacy'
    assert stat.S_IMODE(registry.stat().st_mode) == 0o640


def test_stale_update_does_not_drop_registered_containers(registry):
    write_legacy_registry(registry)
    stale = ContainersConfig()
    ContainersConfig().add_new_container('fresh', 'Fresh', 'chroot', 'resolute')
    with pytest.raises(RuntimeError, match='metadata changed'):
        stale.update_container_locale('legacy', 'ko_KR.UTF-8')
    stale.refresh_database()
    assert stale.get_containers() == ['legacy', 'fresh']
    stale.update_container_locale('legacy', 'ko_KR.UTF-8')
    assert ContainersConfig().get_containers() == ['legacy', 'fresh']


def test_integrity_repairs_only_known_registered_entries(registry):
    # Exercise the CLI method without loading D-Bus or running any container command.
    source = Path(__file__).resolve().parents[2] / 'tools' / 'libertine-container-manager.in'
    tree = ast.parse(source.read_text(encoding='utf-8'))
    cli = next(node for node in tree.body if isinstance(node, ast.ClassDef)
               and node.name == 'LibertineContainerManager')
    method = next(node for node in cli.body if isinstance(node, ast.FunctionDef)
                  and node.name == 'fix_integrity')
    namespace = {}
    exec(compile(ast.Module(body=[method], type_ignores=[]), str(source), 'exec'), namespace)

    orphan = registry.parent.parent / 'unregistered-rootfs'
    orphan.mkdir(parents=True)
    sentinel = orphan / 'sentinel'
    sentinel.touch()
    targets = {'removed': Mock(), 'ready': Mock()}
    resolve = Mock(side_effect=targets.__getitem__)
    loaded = [{'id': 'legacy'}, {'id': 'unknown', 'installStatus': 'unknown'},
              {'id': 'removed', 'installStatus': 'removing'}, {'id': 'ready', 'installStatus': 'ready'}]
    manager = SimpleNamespace(containers_config=SimpleNamespace(container_list={'containerList': loaded}),
                              _container=resolve, destroy_container=Mock())
    namespace['fix_integrity'](manager, None)
    assert [call.args for call in resolve.call_args_list] == [('removed',), ('ready',)]
    manager.destroy_container.assert_called_once_with(targets['removed'], force=False)
    targets['ready'].exec_command.assert_called_once_with('dpkg --configure -a')
    assert sentinel.is_file()


def test_service_create_keeps_readiness_after_unrelated_edit(registry, monkeypatch):
    from importlib import import_module
    from libertine.service.tasks import create_task

    write_legacy_registry(registry)
    config = ContainersConfig()
    config.add_new_container('new-container', 'New', 'chroot', 'resolute')
    config.update_container_install_status('new-container', 'installing')

    module = import_module('libertine.ContainersConfig')
    write = module.write_container_config_file
    raced = False

    def write_with_race(contents, checksum):
        nonlocal raced
        if not raced:
            raced = True
            ContainersConfig().update_freeze_on_stop('legacy', True)
        return write(contents, checksum)

    def create_files(**_):
        ContainersConfig().update_container_locale('legacy', 'ko_KR.UTF-8')
        monkeypatch.setattr(module, 'write_container_config_file', write_with_race)
        return True

    backend = SimpleNamespace(create_libertine_container=create_files)
    monkeypatch.setattr(create_task, 'LibertineContainer', lambda *_: backend)
    monitor = Mock()
    task = create_task.CreateTask('new-container', 'New', 'resolute', 'chroot', False,
                                  config, None, monitor, None, Mock())
    task._run()

    current = ContainersConfig()
    assert current.get_container_install_status('new-container') == 'ready'
    assert current.get_container_locale('legacy') == 'ko_KR.UTF-8'
    assert current.get_freeze_on_stop('legacy')
    monitor.finished.assert_called_once()
    monitor.error.assert_not_called()


def test_service_reports_changed_registration_without_deleting_it(registry, monkeypatch):
    from libertine.service.tasks import create_task

    config = ContainersConfig()
    config.add_new_container('new-container', 'New', 'chroot', 'resolute')
    config.update_container_install_status('new-container', 'installing')
    rootfs = registry.parent / 'created-rootfs'

    def create_files(**_):
        rootfs.touch()
        ContainersConfig().update_container_install_status('new-container', 'removing')
        return True

    backend = SimpleNamespace(create_libertine_container=create_files)
    monkeypatch.setattr(create_task, 'LibertineContainer', lambda *_: backend)
    monitor = Mock()
    task = create_task.CreateTask('new-container', 'New', 'resolute', 'chroot', False,
                                  config, None, monitor, None, Mock())
    task._run()

    assert rootfs.is_file()
    assert ContainersConfig().get_container_install_status('new-container') == 'removing'
    assert 'was created, but its registration could not be updated' in monitor.error.call_args.args[1]
    monitor.finished.assert_not_called()


def test_cli_completes_registered_container_after_unrelated_edit(registry, monkeypatch):
    from runpy import run_path

    write_legacy_registry(registry)
    source = Path(__file__).resolve().parents[2] / 'tools' / 'libertine-container-manager.in'
    cli = run_path(str(source))['LibertineContainerManager']()
    cli.host_info = Mock()
    cli.host_info.get_host_distro_release.return_value = 'resolute'
    cli.host_info.get_host_locale.return_value = 'C.UTF-8'

    def create_files(*_):
        ContainersConfig().update_container_locale('legacy', 'ko_KR.UTF-8')
        return True

    backend = SimpleNamespace(create_libertine_container=create_files)
    monkeypatch.setitem(cli.create.__func__.__globals__, 'LibertineContainer', lambda *_: backend)
    cli.create(SimpleNamespace(id='new-container', name='New', distro='resolute', type='chroot',
                               multiarch='disable', force=False))

    current = ContainersConfig()
    assert current.get_container_install_status('new-container') == 'ready'
    assert current.get_container_locale('legacy') == 'ko_KR.UTF-8'
