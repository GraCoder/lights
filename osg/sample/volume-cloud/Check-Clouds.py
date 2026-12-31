"""Check Test-Clouds.ps1 sequences. Requires numpy and Pillow."""
from pathlib import Path
import sys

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
    # A scalar PowerShell argument splatted as characters can silently drop --native.
    native = frames(root / 'forward-native.ppm', 48)
    temporal = frames(root / 'forward-temporal.ppm', 48)
    if all(np.array_equal(a, b) for a, b in zip(native, temporal)):
        raise ValueError('Native and temporal captures are identical. Check mode arguments.')
    for mode in ('native', 'temporal'):
        print(mode, 'local brightening events:', flashes(root / f'forward-{mode}.ppm'))


if __name__ == '__main__':
    check(Path(sys.argv[1]))
