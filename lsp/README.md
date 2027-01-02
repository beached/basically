# Basically Language Server

Shows the compiler's errors and warnings in an editor as a file is edited. It
speaks the Language Server Protocol on standard input and output, and needs a
POSIX system.

## Building

```sh
basically -o basically_lsp lsp/basically_lsp.bas
```

## Running

```
basically_lsp [--compiler=path] [--std-dir=directory]
```

| Option       | What it does                                                        |
|--------------|---------------------------------------------------------------------|
| `--compiler` | The compiler to run. It is `basically`, from `PATH`, without it     |
| `--std-dir`  | Passed to the compiler, for a library that is not installed with it |

## Working on the Standard Library

A file in the compiler's library directory is checked as part of its library, not
as a program. When the compiler in use takes its libraries from somewhere else,
such as an installed one, give the server `--std-dir=/path/to/basically/lib`.
Programs checked by that server then use those libraries too

## Vim

With [yegappan/lsp](https://github.com/yegappan/lsp), in `vimrc`:

```vim
autocmd BufNewFile,BufRead *.bas set filetype=basically
autocmd User LspSetup call LspAddServer([#{
      \ name: 'basically',
      \ filetype: 'basically',
      \ path: '/path/to/basically_lsp',
      \ args: []
      \ }])
```

## How it Checks

* It runs `basically --check=json` on the text the editor has, saved or not, once typing pauses
* Checking works out constants by running code, so opening a file can run code from it
* It reports [what `--check` does](../doc/compiling.md): one error per function, or per declaration for syntax errors
* A file of a module is checked on its own. Errors found in the files that it imports are shown in those files

## Completion

It completes members after `.`, and elsewhere the variables, members, top-level
names, types and keywords. It is worked out by checking the program, so:

* In an `import`, the libraries that come with the compiler are listed, not the program's own
* Nothing is listed in a generic function or class that nothing uses, and in a generic one that is used, the names are those for one of the types it is used with
* A line that continues another, and the lines that begin a function or class, are not completed
* Only what the file imports is listed after `.`, apart from the names of the other libraries under `std.`

## Not Yet

Hover and go to definition. The plan is [doc/lsp-plan.md](../doc/lsp-plan.md)
