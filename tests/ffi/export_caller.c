#include "export_lib.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void check( int cond, char const *msg ) {
	if( !cond ) {
		fprintf( stderr, "FAILED: %s\n", msg );
		exit( 1 );
	}
}

int main( int argc, char **argv ) {
	if( argc > 1 ) {
		if( strcmp( argv[1], "pre_fail" ) == 0 ) {
			return math_checked_div( 10, 0 );
		}
		if( strcmp( argv[1], "null_fail" ) == 0 ) {
			math_Vec2 v = { 1.0, 2.0 };
			return (int)math_dot_vec2( NULL, &v );
		}
		if( strcmp( argv[1], "enum_fail" ) == 0 ) {
			return math_status_code( 99 );
		}
		if( strcmp( argv[1], "cstr_null_fail" ) == 0 ) {
			return (int)math_cstr_first_byte( NULL );
		}
		if( strcmp( argv[1], "view_neg_fail" ) == 0 ) {
			int32_t x = 1;
			return (int)math_sum_view( &x, -1 );
		}
	}

	check( math_add( 19, 23 ) == 42, "math_add" );
	check( my_mul( -7, 6 ) == -42, "my_mul (alias + Int16 sext)" );

	math_Vec2 v1 = { 1.5, 2.5 };
	math_Vec2 v2 = { 3.5, 4.5 };
	math_Vec2 vsum = math_add_vec2( v1, v2 );
	check( fabs( vsum.x - 5.0 ) < 1e-12 && fabs( vsum.y - 7.0 ) < 1e-12, "math_add_vec2" );

	math_scale_vec2( &vsum, 2.0 );
	check( fabs( vsum.x - 10.0 ) < 1e-12 && fabs( vsum.y - 14.0 ) < 1e-12, "math_scale_vec2" );

	double dot = math_dot_vec2( &v1, &v2 );
	check( fabs( dot - ( 1.5 * 3.5 + 2.5 * 4.5 ) ) < 1e-12, "math_dot_vec2" );

	math_Big big = math_make_big( 10 );
	check( big.a == 10 && big.b == 20 && big.c == 30 && fabs( big.d - 5.0 ) < 1e-12, "math_make_big" );
	check( math_sum_big( big ) == 70, "math_sum_big" );

	math_Mixed mixed = math_make_mixed( 4 );
	check( mixed.i == 4 && fabsf( mixed.f - 4.5f ) < 1e-6f && fabs( mixed.d - 12.0 ) < 1e-12, "math_make_mixed" );
	check( fabs( math_sum_mixed( mixed ) - 20.5 ) < 1e-12, "math_sum_mixed" );

	math_Small3 s3 = math_make_small3( 5 );
	check( s3.a == 5 && s3.b == 6 && s3.c == 7, "math_make_small3" );
	check( math_sum_small3( s3 ) == 50607, "math_sum_small3" );

	int32_t arr[4] = { 10, 20, 30, 40 };
	check( math_sum_fixed( arr ) == 100, "math_sum_fixed" );

	int32_t x = 41;
	math_inc_out( &x );
	check( x == 42, "math_inc_out" );

	check( math_status_code( math_Status_Ok ) == 100, "math_status_code Ok" );
	check( math_status_code( math_Status_Err ) == 200, "math_status_code Err" );

	check( math_checked_div( 84, 2 ) == 42, "math_checked_div ok" );

	/* Verify union type was exported in header */
	math_Bits bits;
	bits.f = 1.0f;
	check( bits.u == 0x3f800000u, "math_Bits union layout" );

	/* Verify Quad fixed-array field in header */
	math_Quad q = { { 1.0f, 2.0f, 3.0f, 4.0f } };
	check( sizeof( q.v ) == 4 * sizeof( float ), "math_Quad layout" );

	/* Phase 2: CStringView (NULL, empty, non-empty) */
	check( math_cstr_len_opt( NULL ) == -1, "math_cstr_len_opt NULL" );
	check( math_cstr_len_opt( "" ) == 0, "math_cstr_len_opt empty" );
	check( math_cstr_len_opt( "hello" ) == 5, "math_cstr_len_opt hello" );
	check( math_cstr_first_byte( "abc" ) == (uint8_t)'a', "math_cstr_first_byte" );

	/* Phase 2: View( of Int32[] ) and MutableView( of Float64[] ) */
	int32_t nums[5] = { 1, 2, 3, 4, 5 };
	check( math_sum_view( nums, 5 ) == 15, "math_sum_view" );
	check( math_sum_view( NULL, 0 ) == 0, "math_sum_view empty NULL" );

	double buf[3] = { 1.0, 2.5, 4.0 };
	math_scale_view( buf, 3, 2.0 );
	check( fabs( buf[0] - 2.0 ) < 1e-12 && fabs( buf[1] - 5.0 ) < 1e-12 && fabs( buf[2] - 8.0 ) < 1e-12,
	       "math_scale_view" );

	math_Vec2 pts[2] = { { 1.0, 2.0 }, { 3.5, 4.5 } };
	math_Vec2 psum = math_sum_vec2_view( pts, 2 );
	check( fabs( psum.x - 4.5 ) < 1e-12 && fabs( psum.y - 6.5 ) < 1e-12, "math_sum_vec2_view" );

	/* Exported constants */
	check( math_VERSION == 3, "math_VERSION" );
	check( fabs( math_PI_APPROX - 3.14159 ) < 1e-12, "math_PI_APPROX" );
	check( math_ENABLED == true, "math_ENABLED" );
	check( math_DEFAULT_STATUS == math_Status_Ok, "math_DEFAULT_STATUS" );

	return 0;
}
