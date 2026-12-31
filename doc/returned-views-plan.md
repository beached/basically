# Returning Views Plan

[← Back to README](../readme.md)

Functions and methods can return views. How that works, and why, is in [Returning Views](arrays.md#returning-views). This is what is left

The rule for all of it: **a view cannot outlive what it views**

## Customization Points

The point says what is viewed and every block repeats it, so generic code is checked without knowing the type. Today a block is only checked against what its own body returns

```basic
namespace std
	customizable class AsBytes( of T )
		function bytes( readonly value as T ) as View( of Byte[] ) from value
	endclass
endnamespace

customize std.AsBytes( of String )
	function bytes( readonly value as String ) as View( of Byte[] ) from value
		return std.as_bytes( value )
	endfunction
endcustomize

function count_spaces( of T )( readonly text as T ) as Int64
	var bytes = std.AsBytes( of T )( ).bytes( text )      ' borrows text
	' ...
endfunction
```

`from` is needed here, as the method would otherwise view the block's object, which is empty and temporary. A type that builds its bytes when asked would be returning a view of a local, so it uses `std.Source` and its callback instead

## Objects That Hold Views

A function may return an object that holds a view, with the same rules. A range over a document needs this

```basic
function elements( T as Type const, readonly text as String ) as std.json.Elements( of T ) from text

function load( readonly text as String ) as Foo[]
	var items = std.json.elements( Foo, text )    ' items borrows text
	var result as Foo[]
	foreach foo in items                          ' foo is a new Foo, with its own data
		result.append( foo )
	next
	return result                                 ' nothing here borrows
endfunction
```

A method of such an object can name its view member in `from`, so that what it gives outlives the object

```basic
class Cursor
	var text as std.Char8View

	function name( ) as std.Char8View from text      ' not from the cursor
		return std.Char8View( text, 0, 4 )
	endfunction
endclass
```

An object with several view members borrows from all of their sources at first

## Stricter Than Needed

These are rejected, though harmless, and can be allowed later

* What a result views cannot be a temporary, even one used only within the statement, and has to have the parameter's own type
* A constant or literal cannot be returned, though it views nothing that ends
* An operator or property cannot return a view
* A `readonly` number, or other value passed by value, cannot be viewed. It has to be `mutable`
* A view of a parameter cannot be kept past the call. A signature could say that it is, as `from` does for a result

## Error Messages

The line where a view's scope ends is not shown, as the compiler does not record where blocks end

## Testing

The view errors have tests. They have not been run under AddressSanitizer, which would catch a check that is missed

## Open Questions

* How `from` is spelled when a member and a parameter have the same name
* Whether a plain parameter can be named in `from`, which would mean the function cannot change it
* Whether a view member of an element, such as a `std.Char8View` name in a parsed object, can borrow from the text rather than the range
* Whether borrows should end at a view's last use rather than the end of its scope. It only accepts more programs, so it can wait
