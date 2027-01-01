# Customization Points Plan

[← Back to README](../readme.md)

Customization points are built. How they work, and why, is in [Customization Points](compile-time-and-generics.md#customization-points). This is what is left

## Contracts

`pre`, `post` and `invariant` are compile errors in a point or a block.  `post` and `invariant` are wanted later:

* Those in a point apply to every block
* A block can add its own on top.  It asks nothing more of the library by doing so
* A block should not add a `pre`, as the library cannot know to avoid breaking it

## Not Built

* `when`, constructors and destructors in a point or block
* A generic block with `as Name`
* A warning for a misspelled default variable, which declares a new one and leaves the default in place
* A required function with no result type does not yet stop a block's from returning a value
* A default that uses what only a block has is reported when the point is used with such a block, not at the point itself

## Error Messages

An error that involves a block names the block and where it is. Still to check:

* With no block, say that the point's body was used
* When a function changes the object and is called on a readonly one, show the line in the block that changes it

## Open Questions

* The keywords `customizable` and `customize`
* Whether a generic block with a `where` wins over one without, as for functions
* Whether one generic block can be more exact than another, such as `MyType( of T[] )` over `MyType( of T )`, instead of being an error
* Whether a point can take numbers, or more than one type
* Constants worked out while compiling that use a point
* Shared libraries: a program's block cannot change code already compiled
