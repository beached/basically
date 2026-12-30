namespace animals
	function legs( ) as Int64
		return 2
	endfunction

	private function bird_sound( ) as String
		return "chirp"
	endfunction

	function bird( ) as String
		return bird_sound( )
	endfunction
endnamespace
