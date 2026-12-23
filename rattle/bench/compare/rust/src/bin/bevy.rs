use std::hint::black_box;

use bevy_ecs::prelude::*;
use compare::{ENTITY_COUNT, SPARSE_COUNT, SPARSE_STRIDE, measure};

#[derive(Component)]
struct C<const N: usize>(i64);

fn main() {
    {
        let mut world = World::new();
        let mut entities = Vec::with_capacity(ENTITY_COUNT as usize);
        measure("create_destroy", ENTITY_COUNT, || {
            entities.clear();
            for _ in 0..ENTITY_COUNT {
                entities.push(world.spawn_empty().id());
            }
            for &entity in &entities {
                black_box(world.despawn(entity));
            }
        });
    }
    {
        let mut world = World::new();
        let entities: Vec<Entity> = (0..ENTITY_COUNT).map(|_| world.spawn_empty().id()).collect();
        measure("add_remove", ENTITY_COUNT, || {
            for (value, &entity) in entities.iter().enumerate() {
                world.entity_mut(entity).insert(C::<0>(value as i64));
            }
            for &entity in &entities {
                world.entity_mut(entity).remove::<C<0>>();
            }
        });
    }
    {
        let mut world = World::new();
        for i in 0..ENTITY_COUNT {
            world.spawn(C::<0>(i));
        }
        let mut query = world.query::<&C<0>>();
        measure("iterate_1", ENTITY_COUNT, || {
            let mut total = 0i64;
            query.iter(&world).for_each(|c0| total = total.wrapping_add(c0.0));
            black_box(total);
        });
    }
    {
        let mut world = World::new();
        for i in 0..ENTITY_COUNT {
            world.spawn((C::<0>(i), C::<1>(i + 1)));
        }
        let mut query = world.query::<(&C<0>, &C<1>)>();
        measure("iterate_2", ENTITY_COUNT, || {
            let mut total = 0i64;
            query.iter(&world).for_each(|(c0, c1)| total = total.wrapping_add(c0.0).wrapping_add(c1.0));
            black_box(total);
        });
    }
    {
        let mut world = World::new();
        for i in 0..ENTITY_COUNT {
            world.spawn((C::<0>(i), C::<1>(i + 1), C::<2>(i + 2), C::<3>(i + 3), C::<4>(i + 4), C::<5>(i + 5), C::<6>(i + 6), C::<7>(i + 7)));
        }
        let mut query = world.query::<(&C<0>, &C<1>, &C<2>, &C<3>, &C<4>, &C<5>, &C<6>, &C<7>)>();
        measure("iterate_8", ENTITY_COUNT, || {
            let mut total = 0i64;
            query.iter(&world).for_each(|(c0, c1, c2, c3, c4, c5, c6, c7)| {
                for value in [c0.0, c1.0, c2.0, c3.0, c4.0, c5.0, c6.0, c7.0] {
                    total = total.wrapping_add(value);
                }
            });
            black_box(total);
        });
    }
    {
        let mut world = World::new();
        for i in 0..ENTITY_COUNT {
            let mut entity = world.spawn(C::<0>(i));
            if i % SPARSE_STRIDE == 0 {
                entity.insert(C::<1>(i + 1));
            }
        }
        let mut query = world.query::<(&C<0>, &C<1>)>();
        measure("iterate_sparse", SPARSE_COUNT, || {
            let mut total = 0i64;
            query.iter(&world).for_each(|(c0, c1)| total = total.wrapping_add(c0.0).wrapping_add(c1.0));
            black_box(total);
        });
    }
    {
        let mut world = World::new();
        for _ in 0..ENTITY_COUNT {
            world.spawn(C::<0>(0));
        }
        let mut query = world.query::<&mut C<0>>();
        measure("write_1", ENTITY_COUNT, || {
            query.iter_mut(&mut world).for_each(|mut c0| c0.0 = c0.0.wrapping_add(1));
            black_box(&mut world);
        });
    }
}
