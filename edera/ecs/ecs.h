//
// Created by Fabio Gagliardi on 18/11/18.
//

#ifndef EDERA_ECS_H
#define EDERA_ECS_H

#include <mutex>
#include <shared_mutex>

#include "edera/ecs/entities.h"
#include "edera/ecs/components.h"


namespace edera{
    namespace ecs{


        //=====================================================================================
        //  ecs_manager: the entities and the memory of every component
        //
        //  ENTITIES
        //  - reserve_entities(n) first; create_entity() never allocates: in a full table it
        //    aborts (check entities_full(), then expand_entities())
        //  - names are unique: create_entity() of a name already there returns an empty entity
        //  - destroy_entity() removes only the name: pop its components first
        //
        //  COMPONENTS
        //  - register_component<T>(n, signature) once per signature (at most
        //    k_max_components), then get_component<T>() by index or signature anywhere:
        //    every handle sees the same data
        //  - get_component<T>() aborts if the registered T has a different size
        //
        //  instance() is a global manager; other managers can be built as local objects
        //
        //  THREAD SAFETY (same model as blocks_allocator)
        //  - the functions that change the ecs lock it by themselves (exclusive):
        //      reserve_entities, expand_entities, create_entity, destroy_entity,
        //      register_component, component::push/pop/expand
        //  - the other functions do not lock, so they stay fast: while other threads may
        //    change the ecs, hold shared_access() around them (one lock per batch, e.g. a
        //    system update, not per element):
        //        { auto guard = ecs.shared_access();  ...find, get_array, entity_name... }
        //    many threads can hold it at once; the changes wait until all release it.
        //    Pointers from find()/entity_name() stay valid while the guard lives
        //  - never call a changing function while holding shared_access() on the same
        //    thread: deadlock
        //  - shared_access() makes the structure stable, not the values: threads that write
        //    the same element under it need their own lock
        //  - entities_full()/full() checked by one thread can be outdated when it creates:
        //    with many threads, reserve enough room up front
        //=====================================================================================
        class ecs_manager
        {
        public:
            EDERA_STATIC_CONSTEXPR size_t k_max_components = 128;

        public:
            ecs_manager(){
                m_components.table_allocator.reserve(k_max_components);
                m_components.data_allocator.reserve(k_max_components);
                m_components.list_allocator.reserve(k_max_components);
            }//()

            ~ecs_manager() = default;

            ecs_manager(const ecs_manager &)            = delete;
            ecs_manager(ecs_manager &&)                 = delete;
            ecs_manager &operator=(const ecs_manager &) = delete;
            ecs_manager &operator=(ecs_manager &&)      = delete;


            //=================
            //----INSTANCE
            //=================
            static ecs_manager& instance(){
                static ecs_manager manager{};
                return manager;
            }//()


            //=================
            //-----ENTITIES
            //=================
            //shared lock: keeps the ecs as it is (no changes) while the guard lives
            [[nodiscard]] std::shared_lock<std::shared_mutex> shared_access()const{
                return std::shared_lock<std::shared_mutex>(m_access);
            }//()


            //destroys every entity and reserves room for numof_entities
            void reserve_entities(size_t numof_entities){
                std::unique_lock<std::shared_mutex> lock{m_access};
                m_entities.reserve(numof_entities);
            }//()

            //room for numof_entities more
            void expand_entities(size_t numof_entities){
                std::unique_lock<std::shared_mutex> lock{m_access};
                m_entities.expand(numof_entities);
            }//()

            //empty entity if the name (or its hash) is already there
            entity create_entity(const char *_name){
                std::unique_lock<std::shared_mutex> lock{m_access};
                return m_entities.create(_name);
            }//()

            //false if the entity is not there; its components are not touched
            bool destroy_entity(const entity &_e){
                std::unique_lock<std::shared_mutex> lock{m_access};
                return m_entities.remove(_e);
            }//()

            //nullptr if the entity is not there
            const entity::name* entity_name(const entity &_e)const{
                return m_entities.find_name(_e);
            }//()

            bool   contains_entity(const entity &_e)const{ return m_entities.contains(_e); }
            size_t numof_entities()const                 { return m_entities.size(); }
            bool   entities_full()const                  { return m_entities.full(); }


            //===================
            //-----COMPONENTS
            //===================
            //returns the component index, for get_component<T>(index)
            template<typename T>
            size_t register_component(size_t numof_elements, const char *_signature){
                EDERA_MEM_ASSERT(_signature != nullptr);
                const uint32_t signature = edera::hash_utils::hash_sdbm(_signature);
                std::unique_lock<std::shared_mutex> lock{m_access};
                EDERA_MEM_ASSERT(m_components.data_allocator.find_node(signature) == nullptr);   //registered once
                EDERA_MEM_ASSERT(!m_components.data_allocator.full());                          //at most k_max_components

                const size_t index = m_components.data_allocator.size();
                component<T> c;
                c._reserve(m_components, numof_elements, signature);
                return index;
            }//()


            template<typename T>
            component<T> get_component(size_t index){
                EDERA_MEM_ASSERT(m_components.data_allocator.get_node(index)->get_sizeof_type() == sizeof(T));   //same T as registered
                component<T> c;
                c._hook_index(m_components, index);
                c.m_ptr_access = &m_access;
                return c;
            }//()

            //null handle (valid() false) if the signature was never registered
            template<typename T>
            component<T> get_component(const char *_signature){
                EDERA_MEM_ASSERT(_signature != nullptr);
                const uint32_t signature = edera::hash_utils::hash_sdbm(_signature);
                const hooks_allocator::node *_node = m_components.data_allocator.find_node(signature);
                component<T> c;
                if(_node != nullptr){
                    EDERA_MEM_ASSERT(_node->get_sizeof_type() == sizeof(T));   //same T as registered
                    c._hook_signature(m_components, signature);
                    c.m_ptr_access = &m_access;
                }//-
                return c;
            }//()


            size_t numof_components()const{
                return m_components.data_allocator.size();
            }//()


        private:
            ecs_allocator m_components;
            entity_table  m_entities;
            mutable std::shared_mutex m_access;   //exclusive in the changes, shared in shared_access()
        };//[]

    }//{}
}//{}

#endif //EDERA_ECS_H
