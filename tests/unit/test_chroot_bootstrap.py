import os
from subprocess import CompletedProcess
from types import SimpleNamespace
from unittest.mock import Mock, call

import pytest

from libertine import ChrootContainer
from libertine.Libertine import BaseContainer


@pytest.fixture
def chroot(monkeypatch, tmp_path):
    for name in ('LANG', 'LANGUAGE', 'LC_ALL', 'LC_MESSAGES'):
        monkeypatch.setenv(name, 'ko_KR.UTF-8')
    monkeypatch.setenv('APT_TEST_MARKER', 'preserved')
    container = ChrootContainer.LibertineChroot.__new__(ChrootContainer.LibertineChroot)
    container.root_path = str(tmp_path)
    container.container_id = 'test'
    container.installed_release = 'resolute'
    container.locale = 'ko_KR.UTF-8'
    container.apt_command_prefix = 'fakeroot apt-get'
    container.default_packages = []
    container._bwrap_path = lambda: '/usr/bin/bwrap'
    container._build_bwrap_command = lambda: '/usr/bin/bwrap --'
    container._get_ubuntu_base_tarball_url = lambda: 'https://test.invalid/rootfs.tar.gz'
    container._create_libertine_user_data_dir = Mock()
    container._ensure_tls_padding = lambda: True
    container.update_packages = lambda: container.run_in_container('apt-get full-upgrade')
    container.destroy_libertine_container = Mock()

    monkeypatch.setattr(ChrootContainer.requests, 'get', lambda *args, **kwargs: SimpleNamespace(raw=None))
    monkeypatch.setattr(ChrootContainer.tarfile, 'open', lambda **kwargs: SimpleNamespace(extractall=Mock()))
    monkeypatch.setattr(ChrootContainer, 'chown_recursive_dirs', Mock())
    monkeypatch.setattr(BaseContainer, 'create_libertine_container', Mock())
    original_listdir = os.listdir
    monkeypatch.setattr(os, 'listdir', lambda path: [] if str(path).startswith('/etc/apt/') else original_listdir(path))
    command = Mock(return_value=SimpleNamespace(returncode=0, wait=lambda: 0))
    monkeypatch.setattr(ChrootContainer.subprocess, 'Popen', command)
    monkeypatch.setattr(ChrootContainer.psutil, 'Popen', command)
    return container, command


def test_only_initial_locale_commands_use_c_utf8(chroot):
    container, command = chroot
    assert container.create_libertine_container()
    container.start_application(['guest-app'], os.environ.copy())

    calls = command.call_args_list
    assert [call.args[0][-2:] for call in calls[:4]] == [
        ['APT::Sandbox::User=root', 'update'],
        ['--allow-downgrades', 'fakeroot'],
        ['--allow-downgrades', 'locales'],
        ['locale-gen', 'ko_KR.UTF-8'],
    ]
    assert 'Dir::Log::Terminal=' in calls[1].args[0]
    for index, call in enumerate(calls):
        args, env = call.args[0], call.kwargs['env']
        assert env['APT_TEST_MARKER'] == 'preserved'
        assert ('Dir::Log::Terminal=' in args) == (index == 1)
        if index < 4:
            assert env['LANG'] == env['LC_ALL'] == 'C.UTF-8'
            assert 'LANGUAGE' not in env and 'LC_MESSAGES' not in env
        else:
            assert env['LANG'] == env['LC_ALL'] == env['LC_MESSAGES'] == 'ko_KR.UTF-8'
    assert calls[-1].args[0][-1] == 'guest-app'
    assert os.environ['LANG'] == os.environ['LC_ALL'] == 'ko_KR.UTF-8'


def test_apt_bootstrap_failure_aborts_before_locale_setup(chroot):
    container, command = chroot
    command.return_value = SimpleNamespace(returncode=100, wait=lambda: 100)
    assert not container.create_libertine_container()
    assert command.call_count == 1
    container.destroy_libertine_container.assert_called_once_with()
    container._create_libertine_user_data_dir.assert_not_called()


@pytest.fixture
def package_bootstrap(chroot, monkeypatch):
    container, _ = chroot
    container.default_packages = ['maliit-inputcontext-gtk2', 'maliit-inputcontext-gtk3', 'libegl-mesa0']
    container.install_package = Mock(return_value=True)
    query = Mock(return_value=CompletedProcess([], 0, '', ''))
    monkeypatch.setattr(ChrootContainer.subprocess, 'run', query)
    return container, query


@pytest.mark.parametrize('stdout', ['', 'maliit-inputcontext-gtk2:\n  Candidate: (none)\n'])
def test_absent_gtk2_keeps_gtk3_and_egl(package_bootstrap, stdout):
    container, query = package_bootstrap
    query.return_value = CompletedProcess([], 0, stdout, '')
    assert container.create_libertine_container()
    assert query.call_args.args[0][-3:] == ['apt-cache', 'policy', 'maliit-inputcontext-gtk2']
    assert query.call_args.kwargs['env']['LC_ALL'] == 'C.UTF-8'
    assert container.install_package.call_args_list == [
        call('maliit-inputcontext-gtk3', update_cache=False),
        call('libegl-mesa0', update_cache=False),
    ]
    container.destroy_libertine_container.assert_not_called()


def test_available_gtk2_is_still_installed(package_bootstrap):
    container, query = package_bootstrap
    query.return_value = CompletedProcess([], 0, 'maliit-inputcontext-gtk2:\n  Candidate: 1.0-1\n', '')
    assert container.create_libertine_container()
    assert container.install_package.call_args_list == [
        call(package, update_cache=False) for package in container.default_packages
    ]


def test_mandatory_install_error_still_aborts(package_bootstrap, caplog):
    container, _ = package_bootstrap
    container.install_package.return_value = False
    assert not container.create_libertine_container()
    container.install_package.assert_called_once_with('maliit-inputcontext-gtk3', update_cache=False)
    container.destroy_libertine_container.assert_called_once_with()
    assert "Failure installing 'maliit-inputcontext-gtk3'" in caplog.text


def test_gtk2_query_error_is_reported_and_aborts(package_bootstrap):
    container, query = package_bootstrap
    query.return_value = CompletedProcess([], 100, '', 'E: Package lists unreadable')
    with pytest.raises(RuntimeError, match='maliit-inputcontext-gtk2: E: Package lists unreadable'):
        container.create_libertine_container()
    container.install_package.assert_not_called()
    container.destroy_libertine_container.assert_called_once_with()
