"""Type aliases for the modules that still take file objects."""

import io

BinaryFile = (
    io.BufferedReader | io.BufferedWriter | io.BufferedRandom | io.FileIO
)
TextFile = io.TextIOWrapper

__all__ = ["BinaryFile", "TextFile"]
