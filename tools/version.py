"""The firmware header is the only editable Frost build version."""
import os
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def build_version(root=ROOT, channel='release', beta_number=1):
    text = (root / 'firmware/version.h').read_text(encoding='utf-8')
    match = re.search(r'^#define FROST_VERSION "(\d+\.\d+\.\d+)"$', text, re.M)
    if not match:
        raise ValueError('firmware/version.h must define FROST_VERSION as X.Y.Z')
    if channel not in ('beta', 'release') or beta_number < 1:
        raise ValueError('Expected beta/release and a positive beta number')
    return match[1] + (f'-beta.{beta_number}' if channel == 'beta' else '')


def display_text(version, build_tag=None):
    """What GLOBAL SETTINGS > SYSTEM > VERSION shows. A build tag (the fork's builds, e.g. F1216 for
    a 16 December image) goes after a hyphen so a bug report says which image the pedal runs.
    The pedal font has uppercase letters and digits; with a tag the value must fit 12 characters
    (as long as 0.2.1-BETA.3, the longest the screen already shows)."""
    text = version.upper()
    if build_tag:
        if not re.fullmatch(r'[A-Z0-9]{1,6}', build_tag):
            raise ValueError('Build tag must be 1 to 6 uppercase letters or digits: ' + build_tag)
        text += '-' + build_tag
        if len(text) > 12:
            raise ValueError('Version display with the build tag is over 12 characters: ' + text)
    return text


def staged_header(root=ROOT, channel='release', beta_number=1, build_tag=None):
    """build_tag None reads FROST_BUILD_TAG from the environment; '' means no tag."""
    version = build_version(root, channel, beta_number)
    if build_tag is None:
        build_tag = os.environ.get('FROST_BUILD_TAG', '')
    text = (root / 'firmware/version.h').read_text(encoding='utf-8')
    text = re.sub(r'^#define FROST_VERSION .*$', f'#define FROST_VERSION "{version}"', text, flags=re.M)
    return re.sub(r'^#define FROST_VERSION_DISPLAY .*$',
                  f'#define FROST_VERSION_DISPLAY "{display_text(version, build_tag)}"', text, flags=re.M)
