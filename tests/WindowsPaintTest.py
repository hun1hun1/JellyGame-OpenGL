"""Run the Windows OpenGL paint regression with a display, exported content and Pillow."""

import argparse
import json
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

from PIL import Image


def capture(command, content, directory, recording, owner, tint):
    # Hold the players, camera and HUD fixed. Only the jelly ownership changes.
    for jelly in recording['snapshots'][0]['jellies']:
        jelly.update(ownerId=owner, tint=tint)
    path = directory / (owner + '.json')
    path.write_text(json.dumps(recording), encoding='utf-8')
    subprocess.run([*command, '--stage4-play', content, '--snapshots', path.name,
                    '--capture', owner + '.png', '--trace', owner + '.csv'],
                   cwd=directory, check=True, timeout=90)


def check_repaint(directory, suffix, minimum):
    with Image.open(directory / ('me' + suffix)) as red, Image.open(directory / ('other' + suffix)) as blue:
        if red.size != blue.size:
            raise AssertionError('Capture size changed')
        # Compare channel dominance, allowing for lighting, bloom and different GPUs.
        changed = sum(r > b + 40 and new_b > new_r + 40
                      for (r, _, b), (new_r, _, new_b) in
                      zip(red.convert('RGB').getdata(), blue.convert('RGB').getdata()))
        if changed < minimum:
            raise AssertionError(f'{suffix} only {changed} pixels changed from red to blue')
        print(f'{suffix} {changed} pixels changed from red to blue')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('content', type=Path)
    parser.add_argument('--wine', help='Wine executable when running the Windows build on Linux')
    args = parser.parse_args()
    command = [args.wine] if args.wine else []
    command.append(str(args.binary.resolve()))
    source = Path(__file__).parent / 'fixtures/core/playback.json'
    recording = json.loads(source.read_text(encoding='utf-8'))
    recording['snapshots'] = recording['snapshots'][:1]
    snapshot = recording['snapshots'][0]
    snapshot['mode'] = 'color_paint'
    # Keep the two authored jellies in the main view. Spread spawned jellies
    # outside it so that the small minimap has several independent samples.
    jellies = snapshot['jellies']
    for index in range(12):
        jellies.append(dict(jellies[0], id=f'paint-{index}', visualTemplate=0,
                            position=[-75 + 10 * (index % 4), 10, -45 + 10 * (index // 4)]))
    with TemporaryDirectory() as temporary:
        directory = Path(temporary)
        content = os.path.relpath(args.content, directory) if args.wine else str(args.content.resolve())
        capture(command, content, directory, recording, 'me', [255, 20, 20])
        capture(command, content, directory, recording, 'other', [20, 20, 255])
        check_repaint(directory, '.png', 1000)
        check_repaint(directory, '.minimap.png', 5)


if __name__ == '__main__':
    main()
