' import std.task: work that other threads do

import std.time
import std.task_runtime

' What depends on the type of a task's callable and result: the entry that the
' runtime calls, the size and alignment of its block, moving the callable into
' the block, and taking the result out of it
declare function __TaskLayout intrinsic "task_layout" ( work mutable, size as Int64 mutable, align as Int64 mutable ) as Handle
declare function __TaskMoveIn intrinsic "task_move_in" ( work mutable, block as Handle )
' Gives the result, or throws the error, of the finished task whose block this
' is.  from says what type that is
declare function __TaskResult intrinsic "task_take" ( from mutable, block as Handle )
' In the C++ runtime until std.task_runtime has been tested:
' declare function __TaskAllocate lib "basically_runtime" alias "basically_task_new" ( entry as Handle, size as Int64, align as Int64 ) as Handle
' declare function __TaskBlock lib "basically_runtime" alias "basically_task_block" ( task as Handle ) as Handle
' declare function __TaskWait lib "basically_runtime" alias "basically_task_wait" ( task as Handle )
' declare function __TaskFree lib "basically_runtime" alias "basically_task_free" ( task as Handle )
declare function __ArrayOwnHandle intrinsic "array_own_handle" ( values mutable ) as Handle
declare function __MakeMutableView intrinsic "make_mutable_view" ( V as Type const, data as Handle, start as Int64, count as Int64 ) as V
' declare function __TaskStart lib "basically_runtime" alias "basically_task_start" ( task as Handle )
' declare function __TaskDrop lib "basically_runtime" alias "basically_task_drop" ( task as Handle )
' declare function __TaskDetach lib "basically_runtime" alias "basically_task_detach" ( task as Handle )
' declare function __TaskSetToken lib "basically_runtime" alias "basically_task_set_token" ( task as Handle, token as Handle )
' declare function __TaskToken lib "basically_runtime" alias "basically_task_token" ( task as Handle ) as Handle
' declare function __TaskWaitUntil lib "basically_runtime" alias "basically_task_wait_until" ( task as Handle, time as Int64 ) as Boolean
' declare function __TaskStartAfter lib "basically_runtime" alias "basically_task_start_after" ( task as Handle, first as Handle )
' declare function __TasksWait lib "basically_runtime" alias "basically_tasks_wait" ( tasks as Handle[], count as Int64, until_error as Boolean ) as Int64
' declare function __TokenOfTasks lib "basically_runtime" alias "basically_token_of_tasks" ( tasks as Handle[], count as Int64 ) as Handle
' declare function __TaskThreads lib "basically_runtime" alias "basically_task_threads" ( ) as Int64
' declare function __TokenNew lib "basically_runtime" alias "basically_token_new" ( parent as Handle ) as Handle
' declare function __TokenRetain lib "basically_runtime" alias "basically_token_retain" ( token as Handle )
' declare function __TokenRelease lib "basically_runtime" alias "basically_token_release" ( token as Handle )
' declare function __TokenCancelAt lib "basically_runtime" alias "basically_token_cancel_at" ( token as Handle, time as Int64 )
' declare function __TokenIsCancelled lib "basically_runtime" alias "basically_token_is_cancelled" ( token as Handle ) as Boolean

' Makes a task that has the callable, which is moved out of work.  It starts
' when it is given to __TaskStart
unsafe function __TaskNew( work mutable ) as Handle
	var size = 0
	var align = 0
	var entry = __TaskLayout( work, size, align )
	var task = __TaskAllocate( entry, size, align )
	__TaskMoveIn( work, __TaskBlock( task ) )
	return task
endfunction

' A task that is done, waited for when this is made, and freed when it ends
class __FinishedTask
	private var task as Handle

	unsafe function __FinishedTask( task as Handle )
		self.task = task
		__TaskWait( task )
	endfunction

	unsafe function ~__FinishedTask( )
		__TaskFree( task )
	endfunction

	unsafe function block( ) as Handle
		return __TaskBlock( task )
	endfunction
endclass

' Waits for the task, then gives its result or throws its error.  The Task is
' left with no task
unsafe function __TaskTake( from mutable )
	var finished = __FinishedTask( from.__Release( ) )
	return __TaskResult( from, finished.block( ) )
endfunction

namespace std.task
	' What token.check( ) throws
	class CancelledError
		function message( ) as String
			return "The task was cancelled"
		endfunction
	endclass

	' What waiting for a task from std.task.timeout throws when it took too long
	class TimeoutError
		function message( ) as String
			return "The task took too long"
		endfunction
	endclass

	' Says when work is not wanted any more.  Copies are the same token.  The
	' runtime library's token has a count of them, and can be used by several
	' threads at once
	class Token unsafe sendable
		private var state as Handle

		unsafe function Token( )
			state = __TokenNew( __AddressHandle( 0 ) )
		endfunction

		unsafe function Token( readonly other as std.task.Token )
			state = other.state
			if not is_null( state ) then
				__TokenRetain( state )
			endif
		endfunction

		' Takes over a reference to the runtime library's token.  A null one is
		' never cancelled
		unsafe function Token( state as Handle )
			self.state = state
		endfunction

		unsafe function ~Token( )
			if not is_null( state ) then
				__TokenRelease( state )
			endif
		endfunction

		unsafe function __State( ) as Handle
			return state
		endfunction

		unsafe function __CancelAt( time as Int64 )
			__TokenCancelAt( state, time )
		endfunction

		' Cancels it, and those that come from it
		unsafe function cancel( )
			__TokenCancelAt( state, 0 )
		endfunction

		unsafe function is_cancelled( ) as Boolean
			return __TokenIsCancelled( state )
		endfunction

		' Throws a CancelledError when it is cancelled
		function check( )
			if is_cancelled( ) then
				throw std.task.CancelledError( )
			endif
		endfunction

		' Sleeps, but throws a CancelledError as soon as it is cancelled
		unsafe function sleep( of R, P )( time as std.time.BasicDuration( of R, P ) )
			__TokenSleep( state, time.ceil( std.time.Duration ).count( ) )
			check( )
		endfunction

		' A token that is cancelled when this one is, but can be cancelled on its
		' own
		unsafe function child( ) as std.task.Token
			return std.task.Token( __TokenNew( state ) )
		endfunction

		' One that also cancels itself after a time
		unsafe function child( of R, P )( time as std.time.BasicDuration( of R, P ) ) as std.task.Token
			var result = std.task.Token( __TokenNew( state ) )
			result.__CancelAt( __TimeAfter( time.ceil( std.time.Duration ).count( ) ) )
			return result
		endfunction
	endclass

	unsafe function __NoToken( ) as std.task.Token
		return std.task.Token( __AddressHandle( 0 ) )
	endfunction
endnamespace

' The only owner of work that another thread does, whose result is a T.  When it
' is destroyed, work that has not started never does, and work that has is
' cancelled and waited for
class Task( of T )
	private var task as Handle

	unsafe function Task( task as Handle )
		self.task = task
	endfunction

	unsafe function ~Task( )
		if not is_null( task ) then
			__TaskDrop( task )
		endif
	endfunction

	unsafe function __Detach( )
		__TaskDetach( task )
		task = __AddressHandle( 0 )
	endfunction

	unsafe function __Token( ) as std.task.Token
		return std.task.Token( __TaskToken( task ) )
	endfunction

	unsafe function __Handle( ) as Handle
		return task
	endfunction

	' The task, which the Task then has no longer
	unsafe function __Release( ) as Handle
		var released = task
		task = __AddressHandle( 0 )
		return released
	endfunction

	unsafe function __DoneBy( time as Int64 ) as Boolean
		return __TaskWaitUntil( task, time )
	endfunction
endclass

namespace std.task
	' The result of a task whose function has none
	class Done
	endclass

	function __TakesNothing( F as Type const ) as Boolean
		return std.refl.valid( std.refl.value( F )( ) )
	endfunction

	function __TakesToken( F as Type const ) as Boolean
		return not std.task.__TakesNothing( F ) and std.refl.valid( std.refl.value( F )( std.refl.value( std.task.Token ) ) )
	endfunction

	function __HasResult( F as Type const ) as Boolean
		return std.refl.valid( std.refl.sendable( std.refl.typeof( std.refl.value( F )( ) ) ) )
	endfunction

	function __HasTokenResult( F as Type const ) as Boolean
		return std.refl.valid( std.refl.sendable( std.refl.typeof( std.refl.value( F )( std.refl.value( std.task.Token ) ) ) ) )
	endfunction

	' What work has to take
	function __TakesNothingOrToken( F as Type const ) as Boolean
		return std.task.__TakesNothing( F ) or std.task.__TakesToken( F )
	endfunction

	' The result, if there is one, can be given to the thread that waits
	function __SendsResult( F as Type const ) as Boolean
		if std.task.__TakesNothing( F ) then
			return not std.task.__HasResult( F ) or std.refl.sendable( std.refl.typeof( std.refl.value( F )( ) ) )
		endif
		return not std.task.__HasTokenResult( F ) or std.refl.sendable( std.refl.typeof( std.refl.value( F )( std.refl.value( std.task.Token ) ) ) )
	endfunction

	' A task that dropping cancels token for.  One that is not started runs in the
	' thread that waits for it
	unsafe function __Make( of F )( work as F, readonly token as std.task.Token, starts as Boolean )
		var held = __Maybe( of F )( )
		held.value = work
		var task = __TaskNew( held )
		__TaskSetToken( task, token.__State( ) )
		if starts then
			__TaskStart( task )
		endif
		return Task( of std.refl.typeof( work( ) ) )( task )
	endfunction

	' Calls work in another thread.  It takes no arguments, or a token that says
	' when its result is not wanted any more, which is also when parent is
	' cancelled.  It has its own copies of the variables it uses, or they are moved
	' into it
	function run( of F )( readonly work as F, readonly parent as std.task.Token = std.task.__NoToken( ) ) where std.refl.sendable( F ) and std.task.__TakesNothingOrToken( F ) and std.task.__SendsResult( F ) and std.task.__TakesNothing( F ) and std.task.__HasResult( F )
		return std.task.__Make( work, parent.child( ), true )
	endfunction

	function run( of F )( work as F, readonly parent as std.task.Token = std.task.__NoToken( ) ) where std.refl.sendable( F ) and std.task.__TakesNothingOrToken( F ) and std.task.__SendsResult( F ) and std.task.__TakesNothing( F ) and not std.task.__HasResult( F )
		return std.task.__Make( function( ) as std.task.Done
			work( )
			return std.task.Done( )
		endfunction, parent.child( ), true )
	endfunction

	function run( of F )( work as F, readonly parent as std.task.Token = std.task.__NoToken( ) ) where std.refl.sendable( F ) and std.task.__TakesNothingOrToken( F ) and std.task.__SendsResult( F ) and std.task.__TakesToken( F ) and std.task.__HasTokenResult( F )
		var token = parent.child( )
		return std.task.__Make( function( ) work( token ), token, true )
	endfunction

	function run( of F )( work as F, readonly parent as std.task.Token = std.task.__NoToken( ) ) where std.refl.sendable( F ) and std.task.__TakesNothingOrToken( F ) and std.task.__SendsResult( F ) and std.task.__TakesToken( F ) and not std.task.__HasTokenResult( F )
		var token = parent.child( )
		return std.task.__Make( function( ) as std.task.Done
			work( token )
			return std.task.Done( )
		endfunction, token, true )
	endfunction

	' Waits for the task, and gives its result or throws the error it threw
	function wait( of T )( readonly task as Task( of T ) ) as T
		var mine = task
		return __TaskTake( mine )
	endfunction

	' Waits for at most time, and gives whether the task is done.  The task goes
	' on either way
	unsafe function wait_for( of T, R, P )( task as Task( of T ), time as std.time.BasicDuration( of R, P ) ) as Boolean
		return task.__DoneBy( __TimeAfter( time.ceil( std.time.Duration ).count( ) ) )
	endfunction

	' Cancels the task's token.  Work that does not look at it goes on
	function cancel( of T )( task as Task( of T ) )
		var token = task.__Token( )
		token.cancel( )
	endfunction

	' The task, but waiting for it throws a TimeoutError when it is not done time
	' from now.  It is then cancelled, and ends on its own
	unsafe function timeout( of T, R, P )( readonly task as Task( of T ), time as std.time.BasicDuration( of R, P ) ) as Task( of T )
		var mine = task
		var deadline = __TimeAfter( time.ceil( std.time.Duration ).count( ) )
		var token = mine.__Token( )
		token.__CancelAt( deadline )
		return std.task.__Make( function( ) as T
			if not mine.__DoneBy( deadline ) then
				var late = mine.__Token( )
				late.cancel( )
				mine.__Detach( )
				throw std.task.TimeoutError( )
			endif
			return __TaskTake( mine )
		endfunction, token, false )
	endfunction

	unsafe function __Handles( of T )( tasks as Task( of T )[] ) as Handle[]
		var result as Handle[]
		for i = 0 to tasks.size( )
			result.append( tasks[i].__Handle( ) )
		next
		return result
	endfunction

	' A token for a task that uses the results of others, and cancels them with it
	unsafe function __TokenFor( of T )( readonly tasks as Task( of T )[] ) as std.task.Token
		return std.task.Token( __TokenOfTasks( std.task.__Handles( tasks ), tasks.size( ) ) )
	endfunction

	unsafe function __TokenAfter( of T )( task as Task( of T ) ) as std.task.Token
		var handles as Handle[]
		handles.append( task.__Handle( ) )
		return std.task.Token( __TokenOfTasks( handles, 1 ) )
	endfunction

	' Waits until all are done, or a task that ends the wait is: any, or with
	' until_error one that threw.  Gives its index, or -1
	unsafe function __FirstOf( of T )( readonly tasks as Task( of T )[], until_error as Boolean ) as Int64
		return __TasksWait( std.task.__Handles( tasks ), tasks.size( ), until_error )
	endfunction

	' Whether work takes a T, and maybe a token, and whether it then has a result
	function __TakesOne( F as Type const, T as Type const ) as Boolean
		return std.refl.valid( std.refl.value( F )( std.refl.value( T ) ) )
	endfunction

	function __TakesOneAndToken( F as Type const, T as Type const ) as Boolean
		return not std.task.__TakesOne( F, T ) and std.refl.valid( std.refl.value( F )( std.refl.value( T ), std.refl.value( std.task.Token ) ) )
	endfunction

	function __OneHasResult( F as Type const, T as Type const ) as Boolean
		return std.refl.valid( std.refl.sendable( std.refl.typeof( std.refl.value( F )( std.refl.value( T ) ) ) ) )
	endfunction

	function __OneAndTokenHasResult( F as Type const, T as Type const ) as Boolean
		return std.refl.valid( std.refl.sendable( std.refl.typeof( std.refl.value( F )( std.refl.value( T ), std.refl.value( std.task.Token ) ) ) ) )
	endfunction

	' Calls work with the value, and the token when it takes one.  With no result,
	' gives a Done
	function __Apply( of F, T )( work as F, readonly value as T, readonly token as std.task.Token ) where std.task.__TakesOne( F, T ) and std.task.__OneHasResult( F, T )
		return work( value )
	endfunction

	function __Apply( of F, T )( work as F, readonly value as T, readonly token as std.task.Token ) where std.task.__TakesOne( F, T ) and not std.task.__OneHasResult( F, T )
		work( value )
		return std.task.Done( )
	endfunction

	function __Apply( of F, T )( work as F, readonly value as T, readonly token as std.task.Token ) where std.task.__TakesOneAndToken( F, T ) and std.task.__OneAndTokenHasResult( F, T )
		return work( value, token )
	endfunction

	function __Apply( of F, T )( work as F, readonly value as T, readonly token as std.task.Token ) where std.task.__TakesOneAndToken( F, T ) and not std.task.__OneAndTokenHasResult( F, T )
		work( value, token )
		return std.task.Done( )
	endfunction

	function __Give( of F )( work as F ) where std.task.__TakesNothing( F ) and std.task.__HasResult( F )
		return work( )
	endfunction

	function __Give( of F )( work as F ) where std.task.__TakesNothing( F ) and not std.task.__HasResult( F )
		work( )
		return std.task.Done( )
	endfunction

	' What work has to take after a task with a T, or for a T error
	function __TakesValue( F as Type const, T as Type const ) as Boolean
		return std.task.__TakesOne( F, T ) or std.task.__TakesOneAndToken( F, T )
	endfunction

	function __SendsApplied( F as Type const, T as Type const ) as Boolean
		return std.refl.sendable( std.refl.typeof( std.task.__Apply( std.refl.value( F ), std.refl.value( T ), std.refl.value( std.task.Token ) ) ) )
	endfunction

	' Calls work with the task's result when it is done, in another thread, and
	' gives a task for what work gives.  When the task throws, work is not called
	' and the error is the new task's
	unsafe function and_then( of T, F )( readonly task as Task( of T ), readonly work as F ) where std.refl.sendable( F ) and std.task.__TakesValue( F, T ) and std.task.__SendsApplied( F, T )
		var mine = task
		var first = mine.__Handle( )
		var token = std.task.__TokenAfter( mine )
		var result = std.task.__Make( function( ) std.task.__Apply( work, __TaskTake( mine ), token ), token, false )
		__TaskStartAfter( result.__Handle( ), first )
		return result
	endfunction

	' The task, but when it throws an E, the result is what work gives for the
	' error.  Other errors are the new task's
	unsafe function recover( of T, F )( readonly task as Task( of T ), E as Type const, readonly work as F ) as Task( of T ) where std.refl.sendable( F ) and std.task.__TakesValue( F, E ) and std.refl.typeof( std.task.__Apply( work, std.refl.value( E ), std.refl.value( std.task.Token ) ) ) is T
		var mine = task
		var first = mine.__Handle( )
		var token = std.task.__TokenAfter( mine )
		var result = std.task.__Make( function( ) as T
			var given = Optional( of T )( )
			try
				given = std.some( __TaskTake( mine ) )
			catch( e as E )
				given = std.some( std.task.__Apply( work, e, token ) )
			endtry
			return given.take( )
		endfunction, token, false )
		__TaskStartAfter( result.__Handle( ), first )
		return result
	endfunction

	' The same for any error, which work is not given.  When it is the new task that
	' was cancelled, nothing wants its result, so work is not called
	unsafe function recover( of T, F )( readonly task as Task( of T ), readonly work as F ) as Task( of T ) where std.refl.sendable( F ) and std.task.__TakesNothing( F ) and std.refl.typeof( std.task.__Give( work ) ) is T
		var mine = task
		var first = mine.__Handle( )
		var token = std.task.__TokenAfter( mine )
		var result = std.task.__Make( function( ) as T
			var given = Optional( of T )( )
			try
				given = std.some( __TaskTake( mine ) )
			catch( e )
				if token.is_cancelled( ) then
					throw e
				endif
				given = std.some( std.task.__Give( work ) )
			endtry
			return given.take( )
		endfunction, token, false )
		__TaskStartAfter( result.__Handle( ), first )
		return result
	endfunction

	' A task for the results of all, in the same order.  When one throws, waiting
	' for the new task throws the first error, and the others are cancelled
	unsafe function all( of T )( readonly tasks as Task( of T )[] ) as Task( of T[] )
		var mine = tasks
		var token = std.task.__TokenFor( mine )
		return std.task.__Make( function( ) as T[]
			var results as T[]
			var failed = std.task.__FirstOf( mine, true )
			if failed >= 0 then
				token.cancel( )
				results.append( __TaskTake( mine[failed] ) )
			endif
			for i = 0 to mine.size( )
				results.append( __TaskTake( mine[i] ) )
			next
			return results
		endfunction, token, false )
	endfunction

	' A task for the result, or error, of the first that is done.  The others are
	' then cancelled, and end on their own.  With no tasks, a precondition violation
	unsafe function race( of T )( readonly tasks as Task( of T )[] ) as Task( of T )
		if tasks.size( ) = 0 then
			precondition_violation( "no tasks" )
		endif
		var mine = tasks
		var token = std.task.__TokenFor( mine )
		return std.task.__Make( function( ) as T
			var first = std.task.__FirstOf( mine, false )
			token.cancel( )
			for i = 0 to mine.size( )
				if i <> first then
					mine[i].__Detach( )
				endif
			next
			return __TaskTake( mine[first] )
		endfunction, token, false )
	endfunction

	' Whether copying a T copies its bytes, which is faster than moving each
	function __IsPlain( T as Type const ) as Boolean
		return not std.refl.isclass( T ) and not std.refl.isunion( T ) and not std.refl.valid( std.refl.rank( T ) )
	endfunction

	' The results of work for a part of an array.  The part is in order when its
	' elements are plain, and otherwise from last to first, so that each can be
	' moved to work
	function __MapPiece( of T, F )( readonly piece as T[], readonly work as F, readonly token as std.task.Token )
		var results as std.refl.typeof( std.task.__Apply( work, std.refl.value( T ), token ) )[]
		results.reserve( piece.size( ) )
		if std.task.__IsPlain( T ) then
			foreach value in piece
				token.check( )
				results.append( std.task.__Apply( work, value, token ) )
			next
		else
			var rest = piece
			while rest.size( ) > 0
				token.check( )
				results.append( std.task.__Apply( work, rest.pop( ), token ) )
			wend
		endif
		return results
	endfunction

	' Moves all of values to the end of into
	function __MoveAll( of T )( into as T[] mutable, readonly values as T[] )
		if std.task.__IsPlain( T ) then
			into.append_all( values )
		else
			var rest = values
			rest.reverse( )
			while rest.size( ) > 0
				into.append( rest.pop( ) )
			wend
		endif
	endfunction

	' Moves the array out of a variable, which is then empty
	function __TakeArray( of T )( from as T[] mutable ) as T[]
		var result as T[]
		swap( result, from )
		return result
	endfunction

	' What work gives for each value, in the same order.  Each thread has several
	' parts of the array, so that one slow part does not leave the others waiting.
	' The first error cancels the rest, and is thrown once they have ended
	unsafe function parallel_map( of T, F )( readonly values as T[], readonly work as F, readonly parent as std.task.Token = std.task.__NoToken( ) ) where std.refl.sendable( T ) and std.refl.sendable( F ) and std.refl.copyable( F ) and std.task.__TakesValue( F, T ) and std.task.__SendsApplied( F, T )
		var size = values.size( )
		var count = size
		var pieces = std.math.min( count, __TaskThreads( ) * 4 )
		var tasks as Task( of std.refl.typeof( std.task.__MapPiece( values, work, parent ) ) )[]
		tasks.reserve( pieces )
		' From the last part to the first, as elements are moved from the end
		if std.task.__IsPlain( T ) then
			while pieces > 0
				pieces = pieces - 1
				var start = count * pieces / ( pieces + 1 )
				var piece = values.slice( start, count - start )
				count = start
				tasks.append( std.task.run( function( token as std.task.Token ) std.task.__MapPiece( piece, work, token ), parent ) )
			wend
		else
			var rest = values
			while pieces > 0
				pieces = pieces - 1
				var start = count * pieces / ( pieces + 1 )
				var piece as T[]
				piece.reserve( count - start )
				while rest.size( ) > start
					piece.append( rest.pop( ) )
				wend
				count = start
				tasks.append( std.task.run( function( token as std.task.Token ) std.task.__MapPiece( std.task.__TakeArray( piece ), work, token ), parent ) )
			wend
		endif
		var parts = std.task.wait( std.task.all( tasks ) )
		var results as std.refl.typeof( std.task.__Apply( work, std.refl.value( T ), parent ) )[]
		results.reserve( size )
		while parts.size( ) > 0
			std.task.__MoveAll( results, parts.pop( ) )
		wend
		return results
	endfunction

	' Lets the task run on its own.  Its result, or error, is not kept.  It ends
	' with the program, whether it is finished or not
	function detach( of T )( readonly task as Task( of T ) )
		var mine = task
		mine.__Detach( )
	endfunction

	' Carries an owned array buffer into a scoped worker task whose parent waits
	' for all tasks to finish before returning
	class __SharedBuffer unsafe sendable
		private var base as Handle

		unsafe function __SharedBuffer( base as Handle )
			self.base = base
		endfunction

		unsafe function __Base( ) as Handle
			return base
		endfunction
	endclass

	function __TakesChunk( F as Type const, V as Type const ) as Boolean
		return std.refl.valid( std.refl.value( F )( std.refl.value( Int64 ), std.refl.value( V ) ) )
	endfunction

	function __TakesChunkAndToken( F as Type const, V as Type const ) as Boolean
		return not std.task.__TakesChunk( F, V ) and std.refl.valid( std.refl.value( F )( std.refl.value( Int64 ), std.refl.value( V ), std.refl.value( std.task.Token ) ) )
	endfunction

	function __TakesChunkOrToken( F as Type const, V as Type const ) as Boolean
		return std.task.__TakesChunk( F, V ) or std.task.__TakesChunkAndToken( F, V )
	endfunction

	function __ApplyChunk( of F, V )( work as F, index as Int64, readonly chunk as V, readonly token as std.task.Token ) where std.task.__TakesChunk( F, V )
		work( index, chunk )
	endfunction

	function __ApplyChunk( of F, V )( work as F, index as Int64, readonly chunk as V, readonly token as std.task.Token ) where std.task.__TakesChunkAndToken( F, V )
		work( index, chunk, token )
	endfunction

	unsafe function __RunChunks( of F )( V as Type const, readonly buf as std.task.__SharedBuffer, size as Int64, chunk_size as Int64, first_chunk as Int64, last_chunk as Int64, readonly work as F, readonly token as std.task.Token )
		for c = first_chunk to last_chunk
			token.check( )
			var start = c * chunk_size
			var count = std.math.min( chunk_size, size - start )
			var chunk = __MakeMutableView( V, buf.__Base( ), start, count )
			std.task.__ApplyChunk( work, start, chunk, token )
		next
	endfunction

	unsafe function __RunRows( of F )( V as Type const, readonly buf as std.task.__SharedBuffer, cols as Int64, first_row as Int64, last_row as Int64, readonly work as F, readonly token as std.task.Token )
		for y = first_row to last_row
			token.check( )
			var row = __MakeMutableView( V, buf.__Base( ), y * cols, cols )
			std.task.__ApplyChunk( work, y, row, token )
		next
	endfunction

	' Runs work in parallel over disjoint chunks of target, passing each chunk's
	' starting element index and a MutableView( of T[] ) of up to chunk_size
	' elements.  Waits for all tasks to finish before returning; the first error
	' cancels the rest and is thrown once they have ended
	unsafe function parallel_for_chunks( of T, F )( target as T[] mutable, chunk_size as Int64, readonly work as F, readonly parent as std.task.Token = std.task.__NoToken( ) ) where std.refl.sendable( T ) and std.refl.sendable( F ) and std.refl.copyable( F ) and std.task.__TakesChunkOrToken( F, MutableView( of T[] ) )
		if chunk_size <= 0 then
			precondition_violation( "chunk_size must be positive" )
		endif
		var size = target.size( )
		if size = 0 then
			return
		endif
		var base = __ArrayOwnHandle( target )
		var total_chunks = ( size + chunk_size - 1 ) / chunk_size
		var pieces = std.math.min( total_chunks, __TaskThreads( ) * 4 )
		var tasks as Task( of std.task.Done )[]
		tasks.reserve( pieces )
		var remaining = total_chunks
		while pieces > 0
			pieces = pieces - 1
			var first_chunk = remaining * pieces / ( pieces + 1 )
			var last_chunk = remaining
			remaining = first_chunk
			var buf = std.task.__SharedBuffer( base )
			tasks.append( std.task.run( function( token as std.task.Token )
				std.task.__RunChunks( MutableView( of T[] ), buf, size, chunk_size, first_chunk, last_chunk, work, token )
			endfunction, parent ) )
		wend
		_ = std.task.wait( std.task.all( tasks ) )
	endfunction

	' Runs work in parallel over disjoint rows of a 2D array target, passing each
	' row index and a MutableView( of T[,] ) of that row.  Waits for all tasks to
	' finish before returning; the first error cancels the rest and is thrown once
	' they have ended
	unsafe function parallel_for_rows( of T, F )( target as T[,] mutable, readonly work as F, readonly parent as std.task.Token = std.task.__NoToken( ) ) where std.refl.sendable( T ) and std.refl.sendable( F ) and std.refl.copyable( F ) and std.task.__TakesChunkOrToken( F, MutableView( of T[,] ) )
		var rows = target.size( 0 )
		var cols = target.size( 1 )
		if rows = 0 then
			return
		endif
		var base = __ArrayOwnHandle( target )
		var pieces = std.math.min( rows, __TaskThreads( ) * 4 )
		var tasks as Task( of std.task.Done )[]
		tasks.reserve( pieces )
		var remaining = rows
		while pieces > 0
			pieces = pieces - 1
			var first_row = remaining * pieces / ( pieces + 1 )
			var last_row = remaining
			remaining = first_row
			var buf = std.task.__SharedBuffer( base )
			tasks.append( std.task.run( function( token as std.task.Token )
				std.task.__RunRows( MutableView( of T[,] ), buf, cols, first_row, last_row, work, token )
			endfunction, parent ) )
		wend
		_ = std.task.wait( std.task.all( tasks ) )
	endfunction
endnamespace
