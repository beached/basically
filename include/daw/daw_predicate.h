// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/header_libraries
//

#pragma once

#include <daw/daw_lift.h>
#include <daw/daw_move.h>
#include <daw/traits/daw_traits_identity.h>

#include <type_traits>

namespace daw {
	namespace pred_details {
		template<typename F>
		inline constexpr bool can_ebo_v =
		  std::is_class_v<F> and not std::is_final_v<F>;

		template<typename, typename = void>
		struct lifter_t;

		template<typename F>
		struct lifter_t<F, std::enable_if_t<can_ebo_v<F>>> {
			F func;

			constexpr lifter_t( F const &f ) noexcept(
			  std::is_nothrow_copy_constructible_v<F> )
			  : func( f ) {}

			constexpr lifter_t( F &&f ) noexcept(
			  std::is_nothrow_move_constructible_v<F> )
			  : func( f ) {}

			template<typename... Args>
			constexpr auto operator( )( Args &&...args ) const
			  noexcept( std::is_nothrow_invocable_v<F, Args...> ) {
				return func( DAW_FWD( args )... );
			}

			template<typename... Args>
			constexpr auto operator( )( Args &&...args ) noexcept(
			  std::is_nothrow_invocable_v<F, Args...> ) {
				return func( DAW_FWD( args )... );
			}
		};

		template<typename T>
		using lift_t =
		  typename std::conditional_t<can_ebo_v<T>, daw::traits::identity<T>,
		                              daw::traits::identity<lifter_t<T>>>::type;
	} // namespace pred_details
	template<typename F>
	struct Predicate : pred_details::lift_t<F> {
		using i_am_part_of_predicate = void;
		using func_t = pred_details::lift_t<F>;

		constexpr Predicate( F const &f ) noexcept(
		  std::is_nothrow_copy_constructible_v<F> )
		  : func_t( f ) {}
		constexpr Predicate( F &&f ) noexcept(
		  std::is_nothrow_move_constructible_v<F> )
		  : func_t( f ) {}

		constexpr func_t &get_func( ) & noexcept {
			return *this;
		}
		constexpr func_t const &get_func( ) const & noexcept {
			return *this;
		}

		constexpr func_t const &&get_func( ) const && noexcept {
			return std::move( *this );
		}

		constexpr func_t &&get_func( ) && noexcept {
			return std::move( *this );
		}

		template<typename... Args>
		inline constexpr bool operator( )( Args &&...args ) const {
			return static_cast<bool>( get_func( ) )( DAW_FWD( args )... );
		}

		template<typename... Args>
		inline constexpr bool operator( )( Args &&...args ) {
			return static_cast<bool>( get_func( ) )( DAW_FWD( args )... );
		}
	};

	template<typename F>
	struct NotPredicate : pred_details::lift_t<F> {
		using i_am_part_of_predicate = void;
		using func_t = pred_details::lift_t<F>;

		constexpr NotPredicate( F const &f ) noexcept(
		  std::is_nothrow_copy_constructible_v<F> )
		  : func_t( f ) {}

		constexpr NotPredicate( F &&f ) noexcept(
		  std::is_nothrow_move_constructible_v<F> )
		  : func_t( f ) {}

		constexpr func_t &get_func( ) & noexcept {
			return *this;
		}
		constexpr func_t const &get_func( ) const & noexcept {
			return *this;
		}

		constexpr func_t const &&get_func( ) const && noexcept {
			return std::move( *this );
		}

		constexpr func_t &&get_func( ) && noexcept {
			return std::move( *this );
		}

		template<typename... Args>
		inline constexpr bool operator( )( Args &&...args ) const {
			return not( get_func( ) )( DAW_FWD( args )... );
		}

		template<typename... Args>
		inline constexpr bool operator( )( Args &&...args ) {
			return not( get_func( ) )( DAW_FWD( args )... );
		}
	};

	template<typename F>
	inline constexpr NotPredicate<F> operator not( Predicate<F> const &p ) {
		return NotPredicate<F>( p.get_func( ) );
	}

	template<typename F>
	inline constexpr NotPredicate<F> operator not( Predicate<F> &&p ) {
		return NotPredicate<F>( std::move( p ).get_func( ) );
	}

	template<typename F>
	inline constexpr Predicate<F> operator not( NotPredicate<F> const &p ) {
		return Predicate<F>( p.get_func( ) );
	}

	template<typename F>
	inline constexpr Predicate<F> operator not( NotPredicate<F> &&p ) {
		return Predicate<F>( std::move( p ).get_func( ) );
	}

	namespace pred_details {
		template<typename F, typename = void>
		struct wrap_pred {
			using type = Predicate<F>;
		};

		template<typename F>
		struct wrap_pred<Predicate<F>> {
			using type = Predicate<F>;
		};

		template<typename F>
		struct wrap_pred<NotPredicate<F>> {
			using type = NotPredicate<F>;
		};

		template<typename F>
		using wrap_pred_t = typename wrap_pred<F>::type;
	} // namespace pred_details

	template<typename FLhs, typename FRhs>
	struct AndPredicate : pred_details::wrap_pred_t<FLhs>,
	                      pred_details::wrap_pred_t<FRhs> {

		using i_am_part_of_predicate = void;
		using lfunc_t = pred_details::wrap_pred_t<FLhs>;
		using rfunc_t = pred_details::wrap_pred_t<FRhs>;

		inline constexpr AndPredicate( FLhs const &lhs, FLhs const &rhs ) noexcept(
		  std::is_nothrow_copy_constructible_v<FLhs> and
		  std::is_nothrow_copy_constructible_v<FRhs> )
		  : lfunc_t( lhs )
		  , rfunc_t( rhs ) {}

		inline constexpr AndPredicate( FLhs &&lhs, FLhs const &rhs ) noexcept(
		  std::is_nothrow_move_constructible_v<FLhs> and
		  std::is_nothrow_copy_constructible_v<FRhs> )
		  : lfunc_t( std::move( lhs ) )
		  , rfunc_t( rhs ) {}

		inline constexpr AndPredicate( FLhs const &lhs, FLhs &&rhs ) noexcept(
		  std::is_nothrow_copy_constructible_v<FLhs> and
		  std::is_nothrow_move_constructible_v<FRhs> )
		  : lfunc_t( lhs )
		  , rfunc_t( std::move( rhs ) ) {}

		inline constexpr AndPredicate( FLhs &&lhs, FLhs &&rhs ) noexcept(
		  std::is_nothrow_move_constructible_v<FLhs> and
		  std::is_nothrow_move_constructible_v<FRhs> )
		  : lfunc_t( std::move( lhs ) )
		  , rfunc_t( std::move( rhs ) ) {}

		constexpr lfunc_t &get_lfunc( ) & noexcept {
			return *this;
		}
		constexpr lfunc_t const &get_lfunc( ) const & noexcept {
			return *this;
		}

		constexpr lfunc_t const &&get_lfunc( ) const && noexcept {
			return std::move( *this );
		}

		constexpr lfunc_t &&get_lfunc( ) && noexcept {
			return std::move( *this );
		}

		constexpr rfunc_t &get_rfunc( ) & noexcept {
			return *this;
		}

		constexpr rfunc_t const &get_rfunc( ) const & noexcept {
			return *this;
		}

		constexpr rfunc_t const &&get_rfunc( ) const && noexcept {
			return std::move( *this );
		}

		constexpr rfunc_t &&get_rfunc( ) && noexcept {
			return std::move( *this );
		}

		template<typename... Args>
		inline constexpr bool operator( )( Args const &...args ) const {
			return get_lfunc( )( args... ) and get_rfunc( )( args... );
		}

		template<typename... Args>
		inline constexpr bool operator( )( Args const &...args ) {
			return get_lfunc( )( args... ) and get_rfunc( )( args... );
		}
	};

	namespace pred_details {
		template<typename, typename = void>
		inline constexpr bool is_pred_type_v = false;

		template<typename T>
		inline constexpr bool
		  is_pred_type_v<T, std::void_t<typename T::i_am_part_of_predicate>> = true;
	} // namespace pred_details

	template<typename Lhs, typename Rhs,
	         std::enable_if_t<pred_details::is_pred_type_v<Lhs> or
	                            pred_details::is_pred_type_v<Rhs>,
	                          std::nullptr_t> = nullptr>
	constexpr auto operator and( Lhs &&lhs, Rhs &&rhs ) {
		return AndPredicate<Lhs, Rhs>( DAW_FWD( lhs ), DAW_FWD( rhs ) );
	}

	template<typename FLhs, typename FRhs>
	struct OrPredicate : pred_details::wrap_pred_t<FLhs>,
	                     pred_details::wrap_pred_t<FRhs> {

		using i_am_part_of_predicate = void;
		using lfunc_t = pred_details::wrap_pred_t<FLhs>;
		using rfunc_t = pred_details::wrap_pred_t<FRhs>;

		inline constexpr OrPredicate( FLhs const &lhs, FLhs const &rhs ) noexcept(
		  std::is_nothrow_copy_constructible_v<FLhs> and
		  std::is_nothrow_copy_constructible_v<FRhs> )
		  : lfunc_t( lhs )
		  , rfunc_t( rhs ) {}

		inline constexpr OrPredicate( FLhs &&lhs, FLhs const &rhs ) noexcept(
		  std::is_nothrow_move_constructible_v<FLhs> and
		  std::is_nothrow_copy_constructible_v<FRhs> )
		  : lfunc_t( std::move( lhs ) )
		  , rfunc_t( rhs ) {}

		inline constexpr OrPredicate( FLhs const &lhs, FLhs &&rhs ) noexcept(
		  std::is_nothrow_copy_constructible_v<FLhs> and
		  std::is_nothrow_move_constructible_v<FRhs> )
		  : lfunc_t( lhs )
		  , rfunc_t( std::move( rhs ) ) {}

		inline constexpr OrPredicate( FLhs &&lhs, FLhs &&rhs ) noexcept(
		  std::is_nothrow_move_constructible_v<FLhs> and
		  std::is_nothrow_move_constructible_v<FRhs> )
		  : lfunc_t( std::move( lhs ) )
		  , rfunc_t( std::move( rhs ) ) {}

		constexpr lfunc_t &get_lfunc( ) & noexcept {
			return *this;
		}
		constexpr lfunc_t const &get_lfunc( ) const & noexcept {
			return *this;
		}

		constexpr lfunc_t const &&get_lfunc( ) const && noexcept {
			return std::move( *this );
		}

		constexpr lfunc_t &&get_lfunc( ) && noexcept {
			return std::move( *this );
		}

		constexpr rfunc_t &get_rfunc( ) & noexcept {
			return *this;
		}

		constexpr rfunc_t const &get_rfunc( ) const & noexcept {
			return *this;
		}

		constexpr rfunc_t const &&get_rfunc( ) const && noexcept {
			return std::move( *this );
		}

		constexpr rfunc_t &&get_rfunc( ) && noexcept {
			return std::move( *this );
		}

		template<typename... Args>
		inline constexpr bool operator( )( Args const &...args ) const {
			return get_lfunc( )( args... ) or get_rfunc( )( args... );
		}

		template<typename... Args>
		inline constexpr bool operator( )( Args const &...args ) {
			return get_lfunc( )( args... ) or get_rfunc( )( args... );
		}
	};

	template<typename Lhs, typename Rhs,
	         std::enable_if_t<pred_details::is_pred_type_v<Lhs> or
	                            pred_details::is_pred_type_v<Rhs>,
	                          std::nullptr_t> = nullptr>
	constexpr auto operator or( Lhs &&lhs, Rhs &&rhs ) {
		return OrPredicate<Lhs, Rhs>( DAW_FWD( lhs ), DAW_FWD( rhs ) );
	}
} // namespace daw
