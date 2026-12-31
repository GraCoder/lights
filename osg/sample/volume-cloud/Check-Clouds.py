"""Check Test-Clouds.ps1 sequences. Requires numpy and Pillow."""
from pathlib import Path
import argparse
import filecmp

import numpy as np
from PIL import Image, ImageFilter


def frames(path, count):
    with path.open('rb') as stream:
        for _ in range(count):
            magic, width, height, limit = stream.readline().split()
            if magic != b'P6' or limit != b'255':
                raise ValueError(f'Unexpected PPM header in {path}')
            shape = (int(height), int(width), 3)
            data = stream.read(int(np.prod(shape)))
            yield np.frombuffer(data, np.uint8).reshape(shape)
        if stream.read(1):
            raise ValueError(f'Extra frames in {path}')


def flashes(path):
    previous = None
    total = 0
    for frame in frames(path, 48):
        if frame.shape != (448, 800, 3):
            raise ValueError('Forward test requires 800 x 448')
        red = frame[:265, :, 0]
        if previous is not None:
            total += np.count_nonzero(red[6:-6, 6:-6] > previous[6:-6, 6:-6] + 20)
        maximum = Image.fromarray(red).filter(ImageFilter.MaxFilter(9))
        previous = np.asarray(maximum, dtype=np.int16)
    return total


def reversals(path):
    # Count both bright and dark single-frame excursions above the horizon.
    red = np.stack([image[:185, :, 0] for image in frames(path, 36)])
    delta = np.diff(red.astype(np.int16), axis=0)
    opposite = np.sign(delta[1:]) != np.sign(delta[:-1])
    excursion = np.minimum(abs(delta[1:]), abs(delta[:-1]))
    return np.count_nonzero(opposite & (excursion >= 4))


def check(root):
    for cloud in ('cumulus', 'stratus', 'cirrus', 'congestus'):
        for scenario in ('motion', 'wind', 'turn'):
            path = root / f'{cloud}-{scenario}.ppm'
            sequence = list(frames(path, 12))
            if np.array_equal(sequence[0], sequence[-1]):
                raise ValueError(f'No motion in {path}')
        for scenario in ('default', 'low', 'high', 'sun', 'away', 'inside', 'above'):
            path = root / f'{cloud}-{scenario}.ppm'
            image, = frames(path, 1)
            if np.array_equal(image, np.broadcast_to(image[0, 0], image.shape)):
                raise ValueError(f'Uniform image in {path}')
    # Compare the same view with increasing moisture against the clear sky.
    clear, = frames(root / 'stratus-clear.ppm', 1)
    differences = []
    for case in ('broken', 'default', 'overcast'):
        image, = frames(root / f'stratus-{case}.ppm', 1)
        differences.append(np.abs(image.astype(float) - clear).mean())
    print('Stratus mean RGB change from clear sky:', [round(float(d), 3) for d in differences])
    grazing, = frames(root / 'stratus-grazing.ppm', 1)
    if not np.ptp(grazing) or len(set(differences)) != 3:
        raise ValueError('Check stratus coverage and grazing view')
    for mode in ('native', 'temporal'):
        for case in ('wind', 'move', 'fast'):
            print(mode, case, 'reversals:', reversals(root / f'thin-{mode}-{case}.ppm'))
        print(mode, 'local brightening events:', flashes(root / f'forward-{mode}.ppm'))


def compare_outputs(root, baseline):
    # Include the PPM headers and all frames, including warm-start motion.
    expected = {p.name for p in baseline.glob('*.ppm')}
    actual = {p.name for p in root.glob('*.ppm')}
    if not expected or actual != expected:
        raise ValueError(f'Capture sets differ or baseline empty: {sorted(expected ^ actual)}')
    changed = [name for name in sorted(expected)
               if not filecmp.cmp(root / name, baseline / name, shallow=False)]
    if changed:
        raise ValueError(f'Captures differ from baseline: {changed}')
    print(f'{len(actual)} captures identical to baseline')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root', type=Path)
    parser.add_argument('--baseline', type=Path, help='Require byte-identical PPM captures')
    args = parser.parse_args()
    check(args.root)
    if args.baseline:
        compare_outputs(args.root, args.baseline)
