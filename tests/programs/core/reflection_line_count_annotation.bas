' EXPECT: exit 0
' OUTPUT: 2 0
' OUTPUT: width true false true
' OUTPUT: height false false false
' std.refl.member_line_count, and std.refl.has_annotation with a generic class
' named without its types

class Tag( of V )
	var value as V
endclass

class MakeTag
	operator ()( of V )( value as V ) as Tag( of V )
		return Tag( of V )( value )
	endoperator
endclass

const tag = MakeTag( )

class Rect
	@tag( 5 ) var width = 0
	var height = 0
endclass

customizable class Names( of T )
endclass

customize Names( of Rect )
	member width
	member height
endcustomize

function Main( ) as Int32
	std.io.println( "{} {}", std.refl.member_line_count( Names( of Rect ) ), std.refl.member_line_count( Rect ) )
	foreach m in std.refl.members( Rect )
		std.io.println( "{} {} {} {}", m.name, std.refl.has_annotation( m, Tag ), std.refl.has_annotation( m, Tag( of String ) ), std.refl.has_annotation( m, Tag( of Int64 ) ) )
	next
	return 0
endfunction
