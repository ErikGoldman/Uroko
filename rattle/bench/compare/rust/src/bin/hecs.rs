use std::hint::black_box;

use compare::{ENTITY_COUNT, SPARSE_COUNT, SPARSE_STRIDE, measure};
use hecs::{Entity, World};

struct C<const N: usize>(i64);

fn main() {
    {
        let mut world = World::new();
        let mut entities = Vec::with_capacity(ENTITY_COUNT as usize);
        measure("create_destroy", ENTITY_COUNT, || {
            entities.clear();
            for _ in 0..ENTITY_COUNT {
                entities.push(world.spawn(()));
            }
            for &entity in &entities {
                world.despawn(entity).unwrap();
            }
        });
    }
    {
        let mut world = World::new();
        let entities: Vec<Entity> = (0..ENTITY_COUNT).map(|_| world.spawn(())).collect();
        measure("add_remove", ENTITY_COUNT, || {
            for (value, &entity) in entities.iter().enumerate() {
                world.insert_one(entity, C::<0>(value as i64)).unwrap();
            }
            for &entity in &entities {
                world.remove_one::<C<0>>(entity).unwrap();
            }
        });
    }
    {
        let mut world = World::new();
        for i in 0..ENTITY_COUNT {
            world.spawn((C::<0>(i),));
        }
        measure("iterate_1", ENTITY_COUNT, || {
            let mut total = 0i64;
            world.query_mut::<&C<0>>().into_iter().for_each(|c0| total = total.wrapping_add(c0.0));
            black_box(total);
        });
    }
    {
        let mut world = World::new();
        for i in 0..ENTITY_COUNT {
            world.spawn((C::<0>(i), C::<1>(i + 1)));
        }
        measure("iterate_2", ENTITY_COUNT, || {
            let mut total = 0i64;
            world.query_mut::<(&C<0>, &C<1>)>().into_iter().for_each(|(c0, c1)| total = total.wrapping_add(c0.0).wrapping_add(c1.0));
            black_box(total);
        });
    }
    {
        let mut world = World::new();
        for i in 0..ENTITY_COUNT {
            world.spawn((C::<0>(i), C::<1>(i + 1), C::<2>(i + 2), C::<3>(i + 3), C::<4>(i + 4), C::<5>(i + 5), C::<6>(i + 6), C::<7>(i + 7)));
        }
        measure("iterate_8", ENTITY_COUNT, || {
            let mut total = 0i64;
            world.query_mut::<(&C<0>, &C<1>, &C<2>, &C<3>, &C<4>, &C<5>, &C<6>, &C<7>)>().into_iter().for_each(|(c0, c1, c2, c3, c4, c5, c6, c7)| {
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
            let entity = world.spawn((C::<0>(i),));
            if i % SPARSE_STRIDE == 0 {
                world.insert_one(entity, C::<1>(i + 1)).unwrap();
            }
        }
        measure("iterate_sparse", SPARSE_COUNT, || {
            let mut total = 0i64;
            world.query_mut::<(&C<0>, &C<1>)>().into_iter().for_each(|(c0, c1)| total = total.wrapping_add(c0.0).wrapping_add(c1.0));
            black_box(total);
        });
    }
    {
        let mut world = World::new();
        for _ in 0..ENTITY_COUNT {
            world.spawn((C::<0>(0),));
        }
        measure("write_1", ENTITY_COUNT, || {
            world.query_mut::<&mut C<0>>().into_iter().for_each(|c0| c0.0 = c0.0.wrapping_add(1));
            black_box(&mut world);
        });
    }
}
