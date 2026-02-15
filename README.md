# Hydra

This part of the Code Of Context (CoC) project. It is intended to run on my local machine activated from the frontend.

## Prerequisites

- GCC or a C11-compatible compiler
- Python 3 with `tkinter` and `Pillow`

Install the Python dependency:

```bash
pip install Pillow
```

## Build

```bash
gcc -o Hydra start_hydra.c -lpthread
```

## Run

```bash
./Hydra
```

The program reads `config.json` from the current directory, so run it from the project root.
