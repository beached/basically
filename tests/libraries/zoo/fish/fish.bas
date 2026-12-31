namespace animals
	function fins( ) as Int64
		return 3
	endfunction

	private function fish_sound( ) as String
		return "blub"
	endfunction

	function fish( ) as String
		return fish_sound( )
	endfunction
endnamespace
