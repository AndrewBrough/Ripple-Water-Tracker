#
# This file is the default set of rules to compile a Pebble application.
#
# Feel free to customize this to your needs.
#
import os
import os.path
import subprocess

top = '.'
out = 'build'


def options(ctx):
    ctx.load('pebble_sdk')


def configure(ctx):
    """
    This method is used to configure your build. ctx.load(`pebble_sdk`) automatically configures
    a build for each valid platform in `targetPlatforms`. Platform-specific configuration: add your
    change after calling ctx.load('pebble_sdk') and make sure to set the correct environment first.
    Universal configuration: add your change prior to calling ctx.load('pebble_sdk').
    """
    ctx.load('pebble_sdk')


# Development builds: `WATER_DEV=1 pebble build` defines
#   WATER_DEV       dev-only logging (src/c/dev_log.h), draw timing and the
#                   "DEV" marker on the main screen
#   WATER_DEV_DATA  simulated history so the history screens always have data
#                   (src/c/dev_data.h)
# A plain `pebble build` includes none of it. Never publish a WATER_DEV build.
DEV_BUILD = os.environ.get('WATER_DEV') == '1'

# Store screenshot builds: `WATER_DEMO=1 pebble build` defines only
# WATER_DEV_DATA, so the history screens have data to show but there's no
# "DEV" marker or debug logging. Use it for app store / README screenshots;
# never publish it either.
DEMO_BUILD = os.environ.get('WATER_DEMO') == '1' and not DEV_BUILD


# The git commit this build was made from, shown at the bottom of the Settings
# screen (APP_COMMIT, see src/c/app_info.h) so a bug report can be traced back
# to the exact code:
#   83598af          a commit
#   83598af-v1.0.0   a tagged commit with no uncommitted changes: a release
#   83598af-dirty    uncommitted changes to tracked files (never shows a tag)
#   unknown          git wasn't available
def git_commit(ctx):
    root = ctx.path.abspath()
    try:
        commit = subprocess.check_output(['git', 'rev-parse', '--short=7', 'HEAD'], cwd=root,
                                         stderr=subprocess.DEVNULL).decode().strip()
    except (OSError, subprocess.CalledProcessError):
        return 'unknown'
    dirty = subprocess.call(['git', 'diff', '--quiet', 'HEAD', '--'], cwd=root,
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) != 0
    if dirty:
        return commit + '-dirty'
    try:
        tag = subprocess.check_output(['git', 'describe', '--tags', '--exact-match', 'HEAD'],
                                      cwd=root, stderr=subprocess.DEVNULL).decode().strip()
    except (OSError, subprocess.CalledProcessError):
        tag = ''  # HEAD isn't tagged
    return commit + ('-' + tag if tag else '')


def build(ctx):
    ctx.load('pebble_sdk')

    if DEV_BUILD:
        from waflib import Logs
        Logs.warn('*** WATER_DEV=1: DEVELOPMENT BUILD with simulated history. Do not publish. ***')
    if DEMO_BUILD:
        from waflib import Logs
        Logs.warn('*** WATER_DEMO=1: SCREENSHOT BUILD with simulated history. Do not publish. ***')

    commit = git_commit(ctx)
    build_worker = os.path.exists('worker_src')
    binaries = []

    cached_env = ctx.env
    for platform in ctx.env.TARGET_PLATFORMS:
        ctx.env = ctx.all_envs[platform]
        ctx.set_group(ctx.env.PLATFORM_NAME)
        ctx.env.append_value('DEFINES', ['APP_COMMIT="{}"'.format(commit)])
        if DEV_BUILD:
            ctx.env.append_value('DEFINES', ['WATER_DEV', 'WATER_DEV_DATA'])
        elif DEMO_BUILD:
            ctx.env.append_value('DEFINES', ['WATER_DEV_DATA'])
        app_elf = '{}/pebble-app.elf'.format(ctx.env.BUILD_DIR)
        ctx.pbl_build(source=ctx.path.ant_glob('src/c/**/*.c'), target=app_elf, bin_type='app')

        if build_worker:
            worker_elf = '{}/pebble-worker.elf'.format(ctx.env.BUILD_DIR)
            binaries.append({'platform': platform, 'app_elf': app_elf, 'worker_elf': worker_elf})
            ctx.pbl_build(source=ctx.path.ant_glob('worker_src/c/**/*.c'),
                          target=worker_elf,
                          bin_type='worker')
        else:
            binaries.append({'platform': platform, 'app_elf': app_elf})
    ctx.env = cached_env

    ctx.set_group('bundle')
    ctx.pbl_bundle(binaries=binaries,
                   js=ctx.path.ant_glob(['src/pkjs/**/*.js',
                                         'src/pkjs/**/*.json',
                                         'src/common/**/*.js']),
                   js_entry_file='src/pkjs/index.js')
