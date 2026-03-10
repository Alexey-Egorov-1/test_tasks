- missing `;` after `enum Side {...}` in `book.hpp`

- project structure would be more clear if source and header files were divided into src/ and include/ directories

- smart pointers are better practice than using new/delete (`client.cpp`) - resource doesn't have to be managed manually

- `#pragma once` may not be supported by every compiler; it has the drawback of treating duplicated files as different files
