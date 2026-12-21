' EXPECT: exit 1
' 250 + 10 would wrap a UInt8.  The counter is never stepped past the bound
FUNCTION Main( args AS String[] ) AS Int32
	VAR count = Int32( 0 )
	FOR i = UInt8( 250 ) TO 255 STEP 10
		count = count + 1
	NEXT
	RETURN count
ENDFUNCTION
